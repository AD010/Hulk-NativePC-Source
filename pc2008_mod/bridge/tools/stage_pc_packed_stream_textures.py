#!/usr/bin/env python3
"""Rebuild complete packed-stream BC textures from authenticated USA inputs.

Keep this generation separate from old pinned texture archives. A sample
archive proves only its eight BC streams; resident-only images are previews.
Never substitute missing high-resolution levels or install source candidates.
"""
import argparse
from collections import Counter
from contextlib import ExitStack
import hashlib
import json
import math
import mmap
from pathlib import Path
import struct
import sys
import tempfile
import zipfile

import packed_bc_streams as packed
import special_texture_mips as special
import xbox_texture_to_dds as x
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from audit_pc_world_witnesses import groups, checked_arc, record

INDEX='ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
TEXTURES='fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e'
STREAMS='4e49b38f7357f37b8563653e928a034ec3bdb3f77bf533ec0acad5e5a4c76229'
SAMPLES='c387ac59dd141a159179cc2c177baf85969b11022e53902653dbf773c0fe2599'
LEAVES=0x9b75ef05
EXPECTED={
    0x6292b:'9a73bd9fbbab51226fa59d853fe4301542d735867f631585c353db21fe3a3259',
    0x6f533f:'c0ccb3bf6692a25b6448c1e8705822d7c7a0ebb257f37b8c715f054afeb58418',
    0x2f693:'e5d00a237d9ea88a599f39267478f1672f34dc064bbc501e2dedda8e3617a272',
    0x958887:'b82caf07ecfe51104c9310d311e16c83564f57c4aac284d17d5ea69530b3d632',
    0x72676fba:'3daa5f51e8881b002d028efbaf0b9cdb2de1e59e39ed28ee6e2841738ea9a704',
    0x5445b9:'d95d5bcc6805c7ffb8732f7405f013a3c1b8d415c8ed8c76d45a4616bf9cc560',
    0x11b7263:'1cc83d4ffc9f1143fee93ddc0dbb4e50b795b1ef06fb0eed03b974e76485012c',
    0xb81d35:'685fd88c375a7024d46c051ff9f2694048f81a4f227329f6701e27693a75729b',
}


def sha(data):return hashlib.sha256(data).hexdigest()


def need(ok,reason):
    if not ok:raise ValueError(reason)


def dds_layout(dds):
    need(len(dds)>=128 and dds[:4]==b'DDS ','BC DDS header')
    h=struct.unpack_from('<31I',dds,4);w,height,n,fmt=h[3],h[2],h[6],h[20]
    need(h[0]==124 and h[18:20]==(32,4) and fmt in (0x31545844,0x33545844,0x35545844) and
         0<w<=8192 and 0<height<=8192 and 1<=n<=max(w,height).bit_length(),'BC DDS layout')
    b=8 if fmt==0x31545844 else 16
    sizes=[((max(1,w>>i)+3)//4)*((max(1,height>>i)+3)//4)*b for i in range(n)]
    need(len(dds)==128+sum(sizes),'BC DDS level extent')
    return w,height,n,fmt,sizes


def native(name,kind,dds):
    w,h,n,_,sizes=dds_layout(dds)
    need(kind in (0,1),'BC TXFL kind')
    return b'TXFL'+name+b'\0'+struct.pack('<B2IfI',kind,w,h,math.sqrt(w*h),n)+struct.pack('<%dI'%n,*sizes)+struct.pack('<BI',0,len(dds))+dds


def special_layout(txfl,name,fmt):
    """Verify the native envelope and complete three-level special DDS."""
    prefix=b'TXFL'+name+b'\0'
    need(txfl.startswith(prefix),'special TXFL identity')
    a=len(prefix)
    kind,w,h,metric,n=struct.unpack_from('<B2IfI',txfl,a)
    need(kind in (0,1) and 0<w<=8192 and 0<h<=8192 and n==3 and fmt in (6,29),
         'special stream native layout')
    need(math.isclose(metric,math.sqrt(w*h),rel_tol=2e-5,abs_tol=.01),'special TXFL metric')
    sizes=list(struct.unpack_from('<3I',txfl,a+17))
    bpp=8 if fmt==29 else 4
    need(sizes==[max(1,w>>i)*max(1,h>>i)*bpp for i in range(n)],'special TXFL mip extents')
    flag,extent=struct.unpack_from('<BI',txfl,a+29);dds=txfl[a+34:]
    need(flag==0 and extent==len(dds)==128+sum(sizes) and dds[:4]==b'DDS ','special DDS extent')
    hdr=struct.unpack_from('<31I',dds,4)
    need(hdr[0]==124 and hdr[2:4]==(h,w) and hdr[6]==n and
         hdr[18:26]==((32,4,113,0,0,0,0,0) if fmt==29 else
                       (32,65,0,32,0xff0000,0xff00,0xff,0xff000000)),
         'special DDS pixel format')
    return w,h,n,dds


def sample_records(path,idx):
    need(sha(path.read_bytes())==SAMPLES,'original stream sample generation')
    result={};seen=set()
    with zipfile.ZipFile(path) as z:
        for info in z.infolist():
            if info.filename=='manifest.txt':continue
            file=Path(info.filename);name,hexkey=file.stem.rsplit('_',1);key=x.resource_hash(name.encode('ascii'));sk=int(hexkey,16)
            need(file.parent==Path('samples') and file.suffix=='.bin' and key not in seen and
                 key in idx['Textures'] and sk==x.resource_hash(name.encode('ascii')+b'_STREAM') and
                 sk in idx['TexStreams'] and info.file_size==idx['TexStreams'][sk][1],'stream sample ownership/extent')
            seen.add(key)
            result[key]=(sk,z.read(info))
    need(len(seen)==10 and set(EXPECTED)<=set(result),'stream sample census')
    return result


def build(index,texture_path,out,*,samples=None,streams=None):
    need((samples is None)!=(streams is None),'choose source samples or complete stream archive')
    index,texture_path,out=map(lambda p:Path(p).resolve(),(index,texture_path,out))
    source=Path(samples if samples is not None else streams).resolve();root=Path(__file__).resolve().parents[3]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,index,texture_path,source)),'private new output required')
    ir=index.read_bytes();need(sha(ir)==INDEX,'USA index identity');idx=groups(ir,'>')
    sample=sample_records(source,idx) if samples is not None else {}
    out.parent.mkdir(parents=True,exist_ok=True)
    with ExitStack() as stack,tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        def mapped(path,pin,group):
            f=stack.enter_context(path.open('rb'));raw=stack.enter_context(mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ))
            need(sha(raw)==pin,'original archive identity: '+path.name);checked_arc(raw,idx[group]);return raw
        tex=mapped(texture_path,TEXTURES,'Textures');stream=mapped(source,STREAMS,'TexStreams') if streams is not None else None
        stage=Path(tmp)/'candidate';bank=stage/'native';bank.mkdir(parents=True);preview=stage/'preview';preview.mkdir()
        counts=Counter();rows=[];deferred=[];seen=set();leaf=None
        for key in sorted(idx['Textures']):
            raw=record(tex,idx['Textures'],key);d=struct.unpack('>13I',raw[-52:]);z=raw.index(0,4);name=raw[4:z];sk=x.resource_hash(name+b'_STREAM')
            if sk not in idx['TexStreams']:continue
            need(sk not in seen,'duplicate stream owner');seen.add(sk);counts['streamed_textures']+=1
            if d[8] not in (18,19,20) or d[9]>>26:
                counts['other_stream_formats']+=1
                need(d[8] in (6,29) and d[9]>>26==0,'unsupported non-BC stream format: %08x'%key)
                if stream is not None:payload=record(stream,idx['TexStreams'],sk)
                elif key in sample:
                    need(sample[key][0]==sk,'special sample stream identity');payload=sample[key][1]
                else:
                    deferred.append({'id':key,'name':name.decode('ascii'),'stream_id':sk,'reason':'source_stream_not_in_sample'})
                    continue
                sn,fmt,txfl=special.decode(raw,key,payload,sk)
                need(sn==name and fmt==d[8],'special stream conversion identity')
                W,H,N,dds=special_layout(txfl,name,fmt)
                (bank/f'{key:08x}.txfl').write_bytes(txfl)
                counts.update(complete_special_textures=1,complete_levels=N)
                rows.append({'id':key,'name':name.decode('ascii'),'stream_id':sk,'width':W,'height':H,'levels':N,
                             'source_sha256':sha(raw),'stream_sha256':sha(payload),'dds_sha256':sha(dds),
                             'native_sha256':sha(txfl),'xenos_gamma_rgb':False,'source_format':fmt})
                continue
            need(d[11]!=0,'unexpected unpacked BC stream in pinned corpus')
            rn,resident=packed.decode(raw,key,stream_key=sk,resident_only=True);need(rn==name,'resident identity')
            w,h,n,fmt,_=dds_layout(resident);need(n==4,'resident level census')
            alloc=max(0,min((w-1).bit_length(),(h-1).bit_length())-4)+1
            need(alloc==2,'resident allocation census')
            counts.update(packed_resident_textures=1,resident_levels=n,previous_allocation_count=alloc,additional_levels=n-alloc)
            if key==LEAVES:
                need((w,h,n,sk)==(32,32,4,0x177b11f3),'leaf resident identity')
                leaf={'id':key,'stream_id':sk,'resident_width':w,'resident_height':h,'resident_levels':n,'dds_sha256':sha(resident),'full_stream_available':stream is not None}
                need(leaf['dds_sha256']=='dcd6cf90999420732977e866090d8eadbd6ad94e6fc85a308b7cca6f9c931cbe','leaf resident witness')
                if stream is None:(preview/'9b75ef05.resident.dds').write_bytes(resident)
            if stream is not None:payload=record(stream,idx['TexStreams'],sk)
            elif key in sample:
                need(sample[key][0]==sk,'sample stream identity');payload=sample[key][1]
            else:
                deferred.append({'id':key,'name':name.decode('ascii'),'stream_id':sk,'reason':'source_stream_not_in_sample'})
                continue
            name,dds=packed.decode(raw,key,payload,sk);W,H,N,F,_=dds_layout(dds)
            need(F==fmt and N>n and dds[-(len(resident)-128):]==resident[128:],'full stream tail identity')
            if key in EXPECTED:need(sha(dds)==EXPECTED[key],'complete sample texture digest')
            txfl=native(name,raw[z+1],dds);(bank/f'{key:08x}.txfl').write_bytes(txfl)
            counts['complete_stream_textures']+=1;counts['complete_levels']+=N
            rows.append({'id':key,'name':name.decode('ascii'),'stream_id':sk,'width':W,'height':H,'levels':N,
                         'source_sha256':sha(raw),'stream_sha256':sha(payload),'dds_sha256':sha(dds),'native_sha256':sha(txfl),
                         'xenos_gamma_rgb':d[7]&1023==0xfe})
        need(seen==set(idx['TexStreams']) and counts['streamed_textures']==5836 and counts['other_stream_formats']==16 and
             counts['packed_resident_textures']==5820 and counts['resident_levels']==23280 and counts['additional_levels']==11640 and leaf is not None,'packed stream corpus drift')
        need(counts['complete_stream_textures']==(5820 if stream is not None else 8),'complete stream coverage')
        need(counts['complete_special_textures']==(16 if stream is not None else 2),'special stream coverage')
        completed={r['id'] for r in rows};pending={r['id'] for r in deferred}
        need(len(completed)==len(rows) and len(pending)==len(deferred) and not completed&pending and
             {r['stream_id'] for r in rows+deferred}==seen and len(rows)+len(deferred)==5836,
             'full stream inventory reconciliation')
        counts['complete_all_formats']=len(rows)
        counts['deferred_stream_textures']=len(deferred)
        report={'format':'HulkPC-all-stream-texture-generation-v2','source_pins':{'index':INDEX,'textures':TEXTURES,'streams' if streams is not None else 'samples':STREAMS if streams is not None else SAMPLES},
                'counts':dict(counts),'leaf':leaf,'records':rows,'deferred':deferred,'full_stream_archive_available':stream is not None,
                'runtime_gamma_verified':False,'installation_approved':False}
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n');stage.rename(out)
    return {k:v for k,v in report.items() if k not in ('records','deferred')}


def build_split(index,texture_path,out,first_part):
    """Recover the exact previously supplied 7-Zip volumes, then build all streams."""
    first=Path(first_part).resolve()
    root=Path(__file__).resolve().parents[3]
    # Reuse the original project extractor instead of a second 7z implementation.
    sys.path.insert(0,str(root/'ci'))
    from audit_hulk_texstreams_split import parts, extract, sha256
    first,second=parts(first)
    need((first.stat().st_size,second.stat().st_size)==(471859200,252506863),
         'original TEXSTREA multipart sizes')
    target=Path(out).resolve()
    need(not target.exists() and all(target!=p and target not in p.parents and p not in target.parents
                                     for p in (root,first,second,Path(index).resolve(),Path(texture_path).resolve())),
         'private new output required')
    with tempfile.TemporaryDirectory(prefix='hulk_pc_streams_') as tmp:
        archive=extract(first,Path(tmp))
        need(sha256(archive)==STREAMS,'restored TEXSTREA original SHA256')
        return build(index,texture_path,target,streams=archive)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('index','textures','out'):p.add_argument('--'+k,type=Path,required=True)
    g=p.add_mutually_exclusive_group(required=True);g.add_argument('--samples',type=Path);g.add_argument('--streams',type=Path)
    g.add_argument('--first-part',type=Path,help='original TEXSTREA.7z.001 next to TEXSTREA.7z.002')
    a=p.parse_args()
    result=build_split(a.index,a.textures,a.out,a.first_part) if a.first_part is not None else build(a.index,a.textures,a.out,samples=a.samples,streams=a.streams)
    print(json.dumps(result,indent=2))
