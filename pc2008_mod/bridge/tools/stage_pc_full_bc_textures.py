"""Native PC TXFL serialization for authenticated BC1/2/3 mip chains.
No runtime approval. Keep new resource IDs as independent candidate records
until their material owners and complete dependencies are resolved.
"""
import math
import struct
import zlib
import hashlib
from collections import Counter
from pathlib import Path
import json
import tempfile
from contextlib import ExitStack

import xbox_texture_to_dds as codec
import build_texture_cache as cache
import build_hulk_pc_bridge as world

PINS={
 'pc_index':'3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a',
 'pc_arc':'a0b1e95022564e91bc4548386cdb8f56ca5d3dacde1be683007018c42687007c',
 'xb_index':'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
 'xb_arc':'fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e',
 'streams':'4e49b38f7357f37b8563653e928a034ec3bdb3f77bf533ec0acad5e5a4c76229',
}

def need(ok,msg):
    if not ok:raise ValueError(msg)

def sha(raw):return hashlib.sha256(raw).hexdigest()

def envelope(name,kind,dds):
    w,h,n,fmt=cache.dds_info(dds)
    need(kind in (0,1) and 0<len(name)<129 and all(33<=c<=126 and c not in (47,92) for c in name),'TXFL identity')
    b=8 if fmt==0x31545844 else 16
    sizes=[((max(1,w>>i)+3)//4)*((max(1,h>>i)+3)//4)*b for i in range(n)]
    need(sum(sizes)==len(dds)-128,'TXFL mip bytes')
    result=b'TXFL'+name+b'\0'+struct.pack('<B2IfI',kind,w,h,math.sqrt(w*h),n)+struct.pack('<%dI'%n,*sizes)+struct.pack('<BI',0,len(dds))+dds
    newname,body=cache.pc_dds(result,codec.resource_hash(name))
    need(newname==name and body==dds,'TXFL roundtrip')
    return result

def original_template(raw,key):
    name,dds=cache.pc_dds(raw,key)
    base=5+len(name)
    kind=raw[base]
    need(envelope(name,kind,dds)==raw,'noncanonical original PC TXFL')
    return name,kind,dds

def check_source(reader,pin):
    reader.file.seek(0)
    need(hashlib.file_digest(reader.file,'sha256').hexdigest()==pin,'original ARC SHA mismatch')

def build(pc_index,pc_arc,xb_index,xb_arc,streams,out):
    paths=dict(pc_index=pc_index,pc_arc=pc_arc,xb_index=xb_index,xb_arc=xb_arc,streams=streams)
    paths={k:Path(v).resolve() for k,v in paths.items()}
    for k in ('pc_index','xb_index'):need(sha(paths[k].read_bytes())==PINS[k],'original index SHA mismatch')
    original=paths['pc_index'].read_bytes();pg=world.parse_index(original);pr=dict(pg)['Textures']
    g=codec.read_index(paths['xb_index'],'usa');xr=g['Textures'];sr=g['TexStreams']
    out=Path(out).resolve();root=Path(__file__).resolve().parents[3]
    need(not out.exists() and all(out!=p and p not in out.parents and out not in p.parents for p in (root,*paths.values())), 'private new output required')
    out.parent.mkdir(parents=True,exist_ok=True)
    counts=Counter();reject=Counter();records=[];replacements={}
    with tempfile.TemporaryDirectory(prefix='.pc-bc-',dir=out.parent) as tmp, ExitStack() as stack:
        stage=Path(tmp)/'candidate';stage.mkdir();bank=stage/'new_textures';bank.mkdir()
        p=stack.enter_context(codec.ArchiveReader(paths['pc_arc'],pr));x=stack.enter_context(codec.ArchiveReader(paths['xb_arc'],xr));s=stack.enter_context(codec.ArchiveReader(paths['streams'],sr))
        for r,k in ((p,'pc_arc'),(x,'xb_arc'),(s,'streams')):check_source(r,PINS[k])
        templates={}
        for k in pr:
            try:templates[k]=original_template(p.read(k),k)
            except (ValueError,struct.error,UnicodeError):continue
        need(len(templates)==1176,'original PC canonical envelope coverage')
        for k in x.keys_in_file_order():
            raw=x.read(k);end=raw.find(b'\0',4,133);need(end>4,'source texture name');name=raw[4:end];sk=codec.resource_hash(name+b'_STREAM');stream=s.read(sk) if sk in sr else None
            try:xname,dds=codec.decode(raw,k,stream,sk if stream is not None else None)
            except (ValueError,struct.error,UnicodeError) as exc:
                reject[str(exc)]+=1;continue
            need(xname==name,'decoded source name')
            counts['decoded']+=1;counts['streamed_decoded']+=stream is not None
            if name.lower().startswith((b'ui_',b'hud_',b'frontend_',b'system_',b'font')):
                counts['platform_ui_excluded']+=1;continue
            kind=raw[end+1];w,h,n,fmt=cache.dds_info(dds)
            if k in pr:
                if k not in templates:counts['shared_noncanonical']+=1;continue
                pn,pk,old=templates[k];W,H,M,F=cache.dds_info(old)
                if pn.upper()!=name.upper() or pk!=kind or F!=fmt or w*H!=h*W or w<W or h<H or n<M or (w,h)==(W,H):
                    counts['shared_incompatible_or_not_higher']+=1;continue
                native=envelope(pn,pk,dds);replacements[k]=native;counts['shared_upgraded']+=1;status='shared_upgraded'
            else:
                native=envelope(name,kind,dds);(bank/f'{k:08x}.txfl').write_bytes(native);counts['new_native_records']+=1;status='new_candidate'
            records.append({'id':k,'name':name.decode('ascii'),'status':status,'width':w,'height':h,'mips':n,'format':fmt,'source_sha256':sha(raw),'stream_sha256':sha(stream) if stream is not None else None,'native_sha256':sha(native)})
        # Preserve the original PC texture ID set and append only the verified
        # higher-resolution replacements. New IDs are not installed here.
        p.file.seek(0);old=p.file.read();end,names=world.parse_arc_footer(old,pr);need(world.pack_arc_footer(pr,names,end)==old[end:],'original PC texture footer')
        rows=dict(pr);result=bytearray(old[:end])
        for k,payload in sorted(replacements.items()):rows[k]=(len(result),len(payload),0);result.extend(payload)
        directory=len(result);result.extend(world.pack_arc_footer(rows,names,directory));struct.pack_into('<I',result,0,directory)
        need(len(result)<=world.ARC_LIMIT and result[4:end]==old[4:end],'native texture ARC bounds or original mutation')
        world.parse_arc_footer(result,rows)
        need(all(rows[k]==v for k,v in pr.items() if k not in replacements),'unselected PC texture changed')
        for k,payload in replacements.items():o,n,_=rows[k];need(result[o:o+n]==payload,'packed texture mismatch')
        groups=[(n,rows if n=='Textures' else r) for n,r in pg];idx=world.pack_index(groups);need(world.parse_index(idx)==groups,'texture index roundtrip')
        data=stage/'Data';data.mkdir();(data/'TEXTURES.ARC').write_bytes(result);(data/'index.ind').write_bytes(idx)
        report={'format':'HulkPC-native-bc-texture-candidate-v1','counts':dict(counts),'rejected':dict(reject),'files':{'TEXTURES.ARC':sha(result),'index.ind':sha(idx)},'original_pc_canonical':len(templates),'source_pins':PINS,'material_dependencies_verified':False,'runtime_verified':False,'installation_approved':False,'records':records}
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');need(not out.exists(),'output exists');stage.rename(out)
    return {k:v for k,v in report.items() if k!='records'}

if __name__=='__main__':
    import argparse
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('pc-index','pc-arc','xb-index','xb-arc','streams','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(build(a.pc_index,a.pc_arc,a.xb_index,a.xb_arc,a.streams,a.out),indent=2))
