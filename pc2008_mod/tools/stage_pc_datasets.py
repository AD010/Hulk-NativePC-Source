#!/usr/bin/env python3
"""Refresh embedded PC Dataset payloads from the exact six-archive generation.
Preserve every other original PC resource. Xbox corpus is decoded and indexed,
not installed: nonempty new datasets need complete native resource conversion.
"""
import argparse
from collections import Counter
from pathlib import Path
import hashlib
import json
import mmap
import struct
import tempfile
import sys
from contextlib import ExitStack
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'bridge'/'tools'))
import build_hulk_pc_bridge as world
from pc_dataset_codec import decode,encode_pc,need

PC_INDEX='3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a'
XB_INDEX='ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
PC_DATASETS='c7bd0931931d9a7fa947607e59727624b00f6aadef5e09c45fe395a171771fd3'
XB_DATASETS='4ee64338b1623a5011791573ebab119238517f117c5be86136369a7257dfcede'
CANDIDATE_INDEX='21c6a300f145592f40315feee9f5d43abb580c8cbd12490e465ecc7b3b1104a1'
ARCHIVES={
 'Textures':('TEXTURES.ARC','a0b1e95022564e91bc4548386cdb8f56ca5d3dacde1be683007018c42687007c','aba41942064bd82b1fa50d9d2f881ebb4fa2ee7763ec1e77c4040aff773708e9'),
 'Animations':('ANIMATIO.ARC','ff2b0c3423e99602d9301f07657d25ea7064ae6f65d713afd2cd9d347ee06bd4','99f3c0759e2778f0edd0ab6831deb913ec0d97e7b6e273052810b1bce742a1bd'),
}

def sha(raw):return hashlib.sha256(raw).hexdigest()

def xb_groups(raw):
    need(sha(raw)==XB_INDEX and struct.unpack_from('>I',raw)[0]==52,'Xbox index identity')
    offsets=struct.unpack_from('>53I',raw,4);groups={}
    for a,b,c in zip(offsets[::2],offsets[1::2],offsets[2::2]):
        name=raw[a:b].split(b'\0',1)[0].decode('ascii');n,=struct.unpack_from('>I',raw,b)
        need(c-b==4+16*n and name not in groups,'Xbox index layout')
        ids=struct.unpack_from('>%dI'%n,raw,b+4);groups[name]={k:struct.unpack_from('>III',raw,b+4+4*n+12*i) for i,k in enumerate(ids)}
    return groups

def mapped(stack,path,pin):
    f=stack.enter_context(Path(path).open('rb'));m=stack.enter_context(mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ));need(sha(m)==pin,'archive identity: '+str(path));return m

def record(arc,rows,key):
    o,n,r=rows[key];need(o>=4 and n>0 and not r and o+n<=len(arc),'archive record extent');return arc[o:o+n]

def prepare(pc_index,pc_datasets,xb_index,xb_datasets,pc_textures,pc_animations,candidate,out):
    pi=Path(pc_index).read_bytes();need(sha(pi)==PC_INDEX,'PC index identity');pg=world.parse_index(pi);base=dict(pg)
    xbox=xb_groups(Path(xb_index).read_bytes());candidate=Path(candidate);ci=(candidate/'index.ind').read_bytes();need(sha(ci)==CANDIDATE_INDEX,'candidate index identity');cg=world.parse_index(ci);final=dict(cg)
    out=Path(out).resolve();root=Path(__file__).resolve().parents[2]
    inputs=[Path(p).resolve() for p in (pc_index,pc_datasets,xb_index,xb_datasets,pc_textures,pc_animations,candidate)]
    need(not out.exists() and all(out!=p and p not in out.parents and out not in p.parents for p in (root,*inputs)),'private new output required')
    out.parent.mkdir(parents=True,exist_ok=True)
    stats=Counter();missing=Counter();embedded=Counter();changed=[]
    with ExitStack() as stack,tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        pc=mapped(stack,pc_datasets,PC_DATASETS);xb=mapped(stack,xb_datasets,XB_DATASETS)
        end,names=world.parse_arc_footer(pc,base['Datasets']);need(world.pack_arc_footer(base['Datasets'],names,end)==pc[end:],'PC dataset directory roundtrip')
        replacements={}
        for group,old_path in (('Textures',pc_textures),('Animations',pc_animations)):
            name,old_pin,new_pin=ARCHIVES[group];old=mapped(stack,old_path,old_pin);new=mapped(stack,candidate/name,new_pin)
            world.parse_arc_footer(old,base[group]);world.parse_arc_footer(new,final[group])
            for k,row in base[group].items():
                if row!=final[group][k]:replacements[group,k]=(record(old,base[group],k),record(new,final[group],k))
        need(len(replacements)==40,'replacement inventory')
        for k,row in xbox['Datasets'].items():
            raw=record(xb,xbox['Datasets'],k);name,gs=decode(raw,'>',xbox,k);stats['xbox_datasets']+=1;stats['xbox_compressed']+=struct.unpack_from('>I',raw)[0]<len(raw)
            stats['xbox_embedded']+=sum(len(rr) for _,_,rr in gs)
            if k not in base['Datasets']:
                stats['xbox_only']+=1;absent=[g for _,g,rr in gs for rid,_ in rr if rid not in final[g]];missing.update(absent);stats['xbox_only_all_ids_present']+=not absent;stats['xbox_only_empty']+=not gs
        need(stats['xbox_datasets']==1114 and stats['xbox_compressed']==76,'Xbox dataset coverage')
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True);target=data/'DATASETS.ARC';rows=dict(base['Datasets'])
        with target.open('w+b') as w:
            w.write(pc[:end])
            for k in base['Datasets']:
                raw=record(pc,base['Datasets'],k);name,gs=decode(raw,'<',base,k);need(encode_pc(name,gs)==raw,'original PC dataset roundtrip');stats['pc_datasets']+=1;changed_groups=[];n=0
                for label,g,rr in gs:
                    new=[]
                    for rid,payload in rr:
                        stats['pc_embedded']+=1
                        if (g,rid) in replacements:
                            before,after=replacements[g,rid];need(payload==before,'embedded resource differs from original global ARC');payload=after;n+=1;embedded[g]+=1
                        new.append((rid,payload))
                    changed_groups.append((label,g,new))
                if n:
                    payload=encode_pc(name,changed_groups);need(decode(payload,'<',final,k)==(name,changed_groups),'refreshed dataset roundtrip');rows[k]=(w.tell(),len(payload),0);w.write(payload);changed.append(k)
                else:need(decode(raw,'<',final,k)==(name,gs),'unmodified dataset references changed')
            directory=w.tell();w.write(world.pack_arc_footer(rows,names,directory));w.seek(0);w.write(struct.pack('<I',directory));w.flush();need(w.seek(0,2)<=world.ARC_LIMIT,'DATASETS candidate exceeds bound')
        with target.open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as check:
            world.parse_arc_footer(check,rows);need(check[4:end]==pc[4:end],'original PC dataset bytes modified');digest=sha(check)
            for k in rows:decode(record(check,rows,k),'<',final,k)
        stats['pc_datasets_refreshed']=len(changed);stats['embedded_replacements']=sum(embedded.values())
        merged=[(g,rows if g=='Datasets' else r) for g,r in cg];idx=world.pack_index(merged);need(world.parse_index(idx)==merged,'merged dataset index');(data/'index.ind').write_bytes(idx)
        report={'format':'HulkPC-datasets-refresh-v1','counts':dict(stats),'embedded_replacements_by_group':dict(embedded),'xbox_only_missing_ids_by_group':dict(missing),'files':{'DATASETS.ARC':digest,'index.ind':sha(idx)},'changed_dataset_ids':changed,'xbox_new_datasets_installed':0,'runtime_verified':False,'installation_approved':False}
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return report

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('pc-index','pc-datasets','xb-index','xb-datasets','pc-textures','pc-animations','candidate','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.pc_index,a.pc_datasets,a.xb_index,a.xb_datasets,a.pc_textures,a.pc_animations,a.candidate,a.out),indent=2))
