#!/usr/bin/env python3
"""Typed EOctVol wire conversion; preserves original coefficient format.
Native reader 0x6168c0 reads 8-byte nodes, 12-byte samples and byte blob.
PC uses (12,12), Xbox (35,30); cross-format coefficient evaluation is NOT
proved. Converted files are private offline candidates, not runtime assets.
"""
import argparse
import json
from pathlib import Path
import struct
import tempfile
from collections import Counter
from audit_model_material_layout import PINS, need, sha, surfaces, evidence
from model_mesh_groups import read
from model_collision_codec import Reader, convert_block
from model_full_footer_codec import convert_trailer

HEADER=(1,0xf76b628f,0,0,0x81ce0f56,0,1)
KEYS=('pc_index','pc_models','pc_exe','xb_index','xb_models')


def graph(raw,source,target):
    r=Reader(raw,source,target,60)
    need(r.take('2IHIIHI')==HEADER,'EOctVol class table')
    for _ in range(2):
        b=r.floats('6f');need(all(a<=v for a,v in zip(b[:3],b[3:])),'EOctVol bounds')
    width,channels,depth,nodes,samples,size=r.take('6I')
    need((width,channels) in ((12,12),(35,30)) and 1<=depth<=7 and nodes>0 and samples>0 and
         size==samples*(width+1) and nodes*8+samples*12+size+5<=len(raw)-r.at,'EOctVol array extent')
    limit=1<<(depth-1);seen=set()
    for _ in range(nodes):
        x,y,z,level,mask=r.take('3H2B')
        need(max(x,y,z)<limit and level<depth and (x,y,z,level) not in seen,'EOctVol node identity')
        seen.add((x,y,z,level))
    seen=set()
    for i in range(samples):
        x,y,z,pad,offset=r.take('4HI')
        need(max(x,y,z)<=limit and pad==0 and offset==i*(width+1) and (x,y,z) not in seen,'EOctVol sample extent/identity')
        seen.add((x,y,z))
    r.out.extend(r.bytes(size));need(r.take('BI')==(0xb7,0),'EOctVol terminator/root')
    return r.at,bytes(r.out),dict(nodes=nodes,samples=samples,coefficient_bytes=size)


def convert(raw,source,target):
    need(len(raw)>=116,'model footer extent')
    # Native model reader 0x5b38e8..0x5b3980, including the three
    # variable-length arrays after the EOctVol object reference.
    r=Reader(raw,source,target,0);stats=Counter()
    for _ in range(2):
        b=r.floats('6f');need(all(a<=v for a,v in zip(b[:3],b[3:])),'model bounds')
    need(raw[:24]==raw[24:48],'duplicate model bounds')
    flags=r.take('4B');need(all(v in (0,1) for v in flags[:3]),'model bool flags')
    floats,=r.take('I');need(floats<=1024,'model float array extent')
    for _ in range(floats):r.floats('f')
    r.take('I');need(r.at==60,'unsupported preceding variable float array')
    count,=struct.unpack_from(source+'I',raw,r.at)
    if count:
        end,body,c=graph(raw,source,target);r.at=end;r.out.extend(body);stats.update({'octvol_'+k:v for k,v in c.items()});stats['octvol_graphs']=1
    else:r.take('I')
    for _ in range(2):r.array('I')
    count,=r.take('I');need(count<=1024,'model bounds array extent')
    for _ in range(count):
        b=r.floats('6f');need(all(a<=v for a,v in zip(b[:3],b[3:])),'model array bounds')
    lane,=r.take('H');need(lane==65535 if flags[0]==0 else lane<=123,'model index lane')
    r.take('2I');r.floats('2f');r.take('2B')
    count,=r.take('I');need(count<=128,'collision block count')
    for _ in range(count):
        end,block,c=convert_block(raw,r.at,source,target,outer_count=False);r.at=end;r.out.extend(block);stats.update(c)
    trailer,n1,n2=convert_trailer(raw[r.at:],source,target);r.out.extend(trailer);stats.update(vectors=n1+n2)
    return bytes(r.out),dict(stats)


def audit(paths,out):
    raw={k:Path(paths[k]).read_bytes() for k in KEYS}
    need(all(sha(raw[k])==PINS[k] for k in KEYS),'original source identity')
    exe=raw['pc_exe']
    for va,code in ((0x61699f,bytes.fromhex('03c903c903c9')),(0x6169cd,bytes.fromhex('8d0c4903c903c9')),(0x6169f8,bytes.fromhex('51508bceffd2')),(0x5b3940,bytes.fromhex('e841a90200')),(0x5b3948,bytes.fromhex('e839a90200')),(0x5b3950,bytes.fromhex('e84af6ffff')),(0x5b3960,bytes.fromhex('e8f4cafcff')),(0x5b3968,bytes.fromhex('e8eccafcff'))):
        off=va-0x401000+0x200;need(exe[off:off+len(code)]==code,'native EOctVol array reader witness')
    report={}
    for label,source,target in (('pc','<','>'),('xb','>','<')):
        g=evidence.groups(raw[label+'_index'],source);arc=raw[label+'_models'];evidence.checked_arc(arc,g['Models']);counts=Counter();deferred=[]
        for k in sorted(g['Models']):
            r=evidence.record(arc,g['Models'],k);name,at,m=surfaces(r,k,source,g['Textures']);end,_=read(r,at,source,len(m));tail=r[end:]
            if tail[60:84]==struct.pack(source+'2IHIIHI',*HEADER):
                stop,body,c=graph(tail,source,target);back=tail[:60]+body+tail[stop:]
                stop2,b,c2=graph(back,target,source);need(stop2==stop and b==tail[60:stop] and c==c2,'EOctVol graph roundtrip')
                counts.update(c);counts['graphs']+=1
            try:native,stats=convert(tail,source,target)
            except (ValueError,struct.error) as exc:deferred.append({'id':k,'name':name,'reason':str(exc)});continue
            need(convert(native,target,source)==(tail,stats),'EOctVol whole footer roundtrip')
            counts['whole_footers']+=1
            if source=='>':(out/f'{k:08x}.footer').write_bytes(native)
        report[label]={'counts':dict(counts),'deferred':deferred}
    for label,expected in (('pc',(1823,8,23753,34065,442845)),('xb',(4174,16,441625,422115,15196140))):
        c=report[label]['counts'];need(tuple(c[k] for k in ('whole_footers','graphs','nodes','samples','coefficient_bytes'))==expected and not report[label]['deferred'],'original whole-footer census drift')
    return {'format':'HulkPC-EOctVol-wire-v1','source_pins':{k:PINS[k] for k in KEYS},'platforms':report,'coefficient_runtime_compatibility_verified':False,'complete_model_serialization_verified':False,'runtime_verified':False,'installation_approved':False}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in KEYS:p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    p.add_argument('--out',type=Path,required=True);a=p.parse_args();out=a.out.resolve()
    root=Path(__file__).resolve().parents[2];inputs=[getattr(a,k).resolve() for k in KEYS]
    need(not out.exists() and all(out!=v and out not in v.parents and v not in out.parents for v in (root,*inputs)),'private new output required')
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';stage.mkdir();report=audit(vars(a),stage)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n');stage.rename(out)
    print(json.dumps(report,indent=2))
