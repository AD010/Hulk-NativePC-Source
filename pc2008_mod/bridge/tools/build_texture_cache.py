#!/usr/bin/env python3
"""Build a local PC DDS replacement cache from matching PC/Xbox EoR textures."""
import argparse
import hashlib
import json
import struct
import re
import zipfile
import tempfile
from contextlib import ExitStack
from pathlib import Path
import xbox_texture_to_dds as x

PC_INDEX = '3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a'

def sha(data):
    return hashlib.sha256(data).hexdigest()

def cache_payload_path(root, row):
    """Private per-resource DDS for ambiguous original content identities."""
    digest=row['pc_dds_sha256']
    x.require(isinstance(digest,str) and re.fullmatch(r'[0-9a-f]{64}',digest),
              'invalid original DDS digest')
    if row.get('archive_only',False):
        key=row['resource_hash']
        x.require(isinstance(key,str) and re.fullmatch(r'[0-9a-f]{8}',key),
                  'invalid archive-only resource hash')
        return root/(key+'-'+digest+'.dds')
    return root/(digest+'.dds')


def pc_textures(path):
    raw=path.read_bytes()
    x.require(sha(raw)==PC_INDEX,'wrong PC index')
    x.convert(raw,'<','>')
    n=struct.unpack_from('<I',raw)[0]
    offsets=struct.unpack_from('<'+'I'*(n+1),raw,4)
    for i in range(0,n,2):
        a,b,c=offsets[i:i+3]
        if raw[a:b].split(b'\0',1)[0]==b'Textures':
            count=struct.unpack_from('<I',raw,b)[0]
            return {struct.unpack_from('<I',raw,b+4+4*j)[0]:
                    struct.unpack_from('<III',raw,b+4+4*count+12*j) for j in range(count)}
    raise ValueError('PC Textures group missing')

def dds_info(data):
    x.require(128<=len(data)<=x.LIMIT and data[:4]==b'DDS ','invalid DDS')
    v=struct.unpack_from('<31I',data,4)
    h,w=v[2:4]; count=v[6] or 1
    x.require(v[0]==124 and v[18]==32 and v[19]&4 and v[20] in (0x31545844,0x33545844,0x35545844)
              and v[27]==0 and 0<w<=8192 and 0<h<=8192 and count<=max(w,h).bit_length(),
              'unsupported DDS format')
    bpb=8 if v[20]==0x31545844 else 16
    size=sum(((max(1,w>>i)+3)//4)*((max(1,h>>i)+3)//4)*bpb for i in range(count))
    x.require(len(data)==128+size,'DDS mip extent mismatch')
    return w,h,count,v[20]

def pc_dds(raw,key):
    x.require(raw[:4]==b'TXFL','not a PC TXFL')
    end=raw.find(b'\0',4,133)
    name=raw[4:end] if end>4 else b''
    x.require(name and all(33<=v<=126 and v not in (47,92) for v in name)
              and x.resource_hash(name)==key,'PC texture name/hash mismatch')
    at=raw.find(b'DDS ',end+1,min(len(raw),512))
    x.require(at>=0,'no embedded DDS in PC TXFL')
    data=raw[at:]
    dds_info(data)
    return name,data

def match(pc,key,xb,stream=None,stream_key=None,*,include_same_resolution=False,resident_only=False,complete_mips=False):
    name,old=pc_dds(pc,key)
    decoder=x.decode_complete if complete_mips else x.decode
    xn,new=decoder(xb,key,stream,stream_key,resident_only=resident_only)
    x.require(name.upper()==xn.upper(),'texture names differ')
    w,h,m,fmt=dds_info(old); W,H,M,F=dds_info(new)
    x.require(fmt==F and W*h==H*w and W>=w and H>=h and M>=m,
              'incompatible BC texture shape or format')
    same=W==w and H==h
    if same:
        x.require(include_same_resolution,'same-resolution Xbox texture disabled')
        # Different container/header bytes alone are not different artwork.
        x.require(old[128:]!=new[128:],'identical BC mip payload')
    return sha(old),new,{'name':name.decode('ascii'),'pc':[w,h,m],'xbox':[W,H,M],
                         'replacement_kind':'original_art' if same else 'higher_resolution'}

def sample_streams(path, entries):
    """Read the owner's indexed sample ZIP without extracting arbitrary paths."""
    if path is None:return {}
    result={}
    with zipfile.ZipFile(path) as z:
        info=z.getinfo('manifest.txt')
        x.require(info.file_size<=65536,'oversized sample manifest')
        lines=z.read(info).decode('utf-8-sig').splitlines()
        for line in lines:
            m=re.fullmatch(r'([A-Za-z0-9_.-]+) hash=0x([0-9A-Fa-f]{8}) offset=(\d+) size=(\d+)',line)
            if not m:continue
            name,key,offset,size=m.groups()
            key=int(key,16);offset=int(offset);size=int(size)
            x.require(key not in result and x.resource_hash(name.encode('ascii')+b'_STREAM')==key
                      and entries.get(key)==(offset,size,0),'sample stream index mismatch')
            info=z.getinfo('samples/'+name+'_'+f'{key:08X}'+'.bin')
            x.require(56<=size<=x.LIMIT and info.file_size==size,'sample extent mismatch')
            raw=z.read(info)
            x.require(x.u32(raw,0)==size-4,'sample stream envelope mismatch')
            result[key]=raw
    x.require(bool(result),'no matching source streams in sample ZIP')
    return result


def is_platform_ui(name):
    return name.lower().startswith((b'ui_',b'hud_',b'frontend_',b'system_'))


def build(pc_index,pc_arc,xb_index,xb_arc,streams,region,out,*,include_same_resolution=False,
          samples=None,include_platform_ui=False,paired_ui_keys=(),allow_archive_only=False,complete_mips=False):
    pc=pc_textures(pc_index); xbox=x.read_index(xb_index,region)
    textures=xbox['Textures']; stream_entries=xbox.get('TexStreams',{})
    x.require(not (streams and samples),'choose full streams ARC or sample ZIP, not both')
    partial=sample_streams(samples,stream_entries)
    if out.exists():raise ValueError('Output already exists')
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.texture-cache-',dir=out.parent) as temp, ExitStack() as stack:
        stage=Path(temp)/'complete';stage.mkdir()
        p=stack.enter_context(x.ArchiveReader(pc_arc,pc))
        b=stack.enter_context(x.ArchiveReader(xb_arc,textures))
        st=stack.enter_context(x.ArchiveReader(streams,stream_entries)) if streams else None
        report=_build_cache(pc,textures,stream_entries,p,b,st,region,stage,
            partial=partial,has_samples=bool(samples),include_same_resolution=include_same_resolution,
            include_platform_ui=include_platform_ui,paired_ui_keys=paired_ui_keys,
            allow_archive_only=allow_archive_only,complete_mips=complete_mips)
        if out.exists():raise ValueError('Output already exists')
        stage.rename(out)
    return report

def _build_cache(pc,textures,stream_entries,pc_reader,xb_reader,stream_reader,region,out,*,
                 partial,has_samples,include_same_resolution,include_platform_ui,paired_ui_keys=(),
                 allow_archive_only=False,complete_mips=False):
    paired_ui_keys=frozenset(paired_ui_keys)
    records=[]; skipped=[]; conflicts=set(); seen={}
    # A byte-identical PC DDS can be used by unrelated resources. Do not
    # substitute it globally unless its original ownership is unique.
    owners={}
    for key in pc_reader.keys_in_file_order():
        # Read outside the codec rejection handler: an incomplete owner map
        # could route a DDS shared by two unrelated original resources.
        raw=pc_reader.read(key)
        try:
            _,old=pc_dds(raw,key)
            digest=sha(old)
            if digest in owners: conflicts.add(digest)
            owners[digest]=key
        except (ValueError, struct.error, UnicodeError):
            continue
    for key in pc_reader.keys_in_file_order():
        if key not in textures:continue
        try:
            p=pc_reader.read(key); b=xb_reader.read(key)
            end=b.find(b'\0',4,133)
            x.require(end>4,'missing Xbox name')
            x.require(include_platform_ui or key in paired_ui_keys or not is_platform_ui(b[4:end]),
                      'platform-specific UI excluded')
            sk=x.resource_hash(b[4:end]+b'_STREAM')
            st=None
            resident_only=False
            if sk in stream_entries:
                if stream_reader is not None:
                    st=stream_reader.read(sk)
                elif sk in partial:
                    st=partial[sk]
                else:
                    resident_only=True
            digest,data,meta=match(p,key,b,st,sk if st is not None or resident_only else None,
                                   include_same_resolution=include_same_resolution,resident_only=resident_only,
                                   **({'complete_mips':True} if complete_mips else {}))
            meta['source_mips']='resident_only' if resident_only else ('stream_and_resident' if st is not None else 'standalone')
            new_sha=sha(data)
            archive_only=digest in conflicts
            if archive_only and not allow_archive_only:
                raise ValueError('ambiguous identical PC DDS')
            row=dict(meta,resource_hash=f'{key:08x}',pc_dds_sha256=digest,xbox_dds_sha256=new_sha)
            if archive_only:
                # A group-qualified ARC record has an exact resource owner
                # even if D3DX's original-content hash has multiple owners.
                # Keep these bytes away from the global runtime DDS aliases.
                row['archive_only']=True
            target=cache_payload_path(out,row)
            if archive_only or digest not in seen:
                with target.open('xb') as f:f.write(data)
            if not archive_only:
                seen[digest]=new_sha
            records.append(row)
        except (ValueError, struct.error, UnicodeError) as exc:
            skipped.append({'resource_hash':f'{key:08x}','reason':str(exc)})
    records=[r for r in records if r.get('archive_only') or r['pc_dds_sha256'] not in conflicts]
    report={'region':region,'pc_count':len(pc),'xbox_count':len(textures),'shared':len(pc.keys() & textures.keys()),
            'include_same_resolution':include_same_resolution,
            'include_platform_ui':include_platform_ui,
            'stream_source':'full_arc' if stream_reader is not None else ('sample_zip' if has_samples else 'none'),
            'replacements':records,'skipped':skipped,'conflicting_pc_dds':sorted(conflicts)}
    if complete_mips:report['mip_decoder']='authored_packed_layout_v2'
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    return report

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('pc-index','pc-arc','xb-index','xb-arc','out'):
        p.add_argument('--'+k,type=Path,required=True)
    p.add_argument('--streams',type=Path)
    p.add_argument('--samples',type=Path,help='owner-provided TexStreams sample ZIP')
    p.add_argument('--include-platform-ui',action='store_true',help='explicitly include console UI resources')
    p.add_argument('--region',choices=x.INDEX_HASHES,required=True)
    p.add_argument('--include-same-resolution',action='store_true',help='also include distinct original Xbox BC mip content at equal dimensions')
    a=p.parse_args()
    r=build(a.pc_index,a.pc_arc,a.xb_index,a.xb_arc,a.streams,a.region,a.out,
            include_same_resolution=a.include_same_resolution,samples=a.samples,
            include_platform_ui=a.include_platform_ui,complete_mips=True)
    print(len(r['replacements']),'matched original Xbox texture replacements; see report.json')

if __name__=='__main__': main()
