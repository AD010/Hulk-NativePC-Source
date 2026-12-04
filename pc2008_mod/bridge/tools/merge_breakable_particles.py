#!/usr/bin/env python3
"""Normalize the expanded particle/QuickData candidate to the older world layout.

The six previously admitted BreakableData offsets must survive unchanged.
Only the seventh verified record is appended. No installation is authorized.
"""
import argparse
import hashlib
import json
import mmap
import sys
from pathlib import Path
import struct
import tempfile

import build_hulk_pc_bridge as world

ORIGINAL_QUICK='03a6f92ae18dbe27e84f5eccac4304489c42754fd5f44271e1306372a73c65aa'
OLD={'index.ind':'25917dc63b170efe35765d86de27b02978bfbd10db4de1ed937e1623cc18e1a0',
     'QUICKDAT.ARC':'3af47f88e266c17b75634bedade6401b709dba8d498d3fb8ab06853cb54b7f81'}
EXPANDED={'index.ind':'833f965eef99e0c16183e0ad1401eaa76a1dba01cb1a9a023f62f9e705fac7b0',
          'QUICKDAT.ARC':'008c7bf847dd1709a1074b9256d24440dc51dff8ff7c34420c6c9000b63ceb4c',
          'PCLEFFEC.ARC':'06b5b074b5cf39fc61c650a90a294cf0fc62c38fe276d749ee33f7349b683e6a'}
NORMALIZED={'index.ind':'7b206727cc107070714e92cb06878ae82a0fbfdc27a4a7d438edba3f0535eb48',
            'QUICKDAT.ARC':'64f7924a172b500b3c20843cd028dcbb632ed3cd546c25f8f70148416d93f490',
            'PCLEFFEC.ARC':EXPANDED['PCLEFFEC.ARC']}
PC_DATASETS='c7bd0931931d9a7fa947607e59727624b00f6aadef5e09c45fe395a171771fd3'
ADDED=0xbdaaa63c
GROUPS={'QuickDatas':'QUICKDAT.ARC','PclEffects':'PCLEFFEC.ARC'}


def need(ok,msg):
    if not ok:raise ValueError(msg)


def sha(data):return hashlib.sha256(data).hexdigest()


def pinned(path,pin,limit):
    need(path.is_file() and not path.is_symlink() and 0<path.stat().st_size<=limit,'candidate extent: '+str(path))
    data=path.read_bytes();need(sha(data)==pin,'candidate identity: '+str(path));return data


def read_candidate(path,pins):
    return {n:pinned(path/'Data'/n,h,world.INDEX_LIMIT if n=='index.ind' else world.ARC_LIMIT) for n,h in pins.items()}


def payload(arc,rows,key):
    o,n,r=rows[key];need(o>=4 and n>0 and not r and o+n<=len(arc),'record extent');return arc[o:o+n]


def normalize(original_index,original_quick,old,expanded):
    base=world.parse_index(original_index);p=dict(base)
    earlier=dict(world.parse_index(old['index.ind']));later=dict(world.parse_index(expanded['index.ind']))
    need(list(p)==list(earlier)==list(later),'index category order')
    need(all(earlier[g]==p[g] for g in p if g!='QuickDatas') and
         all(later[g]==p[g] for g in p if g not in GROUPS),'unrelated index mutation')
    orig=p['QuickDatas'];old_rows=earlier['QuickDatas'];new_rows=later['QuickDatas']
    oa=old['QUICKDAT.ARC'];na=expanded['QUICKDAT.ARC']
    oe,on=world.parse_arc_footer(original_quick,orig);end,names=world.parse_arc_footer(oa,old_rows);ne,nn=world.parse_arc_footer(na,new_rows)
    need(len(orig)==2338 and len(old_rows)==2344 and len(new_rows)==2345 and
         new_rows.keys()-old_rows.keys()=={ADDED} and old_rows.keys()<=new_rows.keys(),'QuickData inventory')
    need(all(old_rows.get(k)==new_rows.get(k)==v and names[k]==nn[k]==on[k] for k,v in orig.items()) and
         oa[4:oe]==na[4:oe]==original_quick[4:oe],'original QuickData changed')
    need(all(payload(oa,old_rows,k)==payload(na,new_rows,k) and names[k]==nn[k] for k in old_rows),'prior QuickData conflict')
    need(new_rows[ADDED][0]>=oe,'new QuickData extent')
    result=bytearray(oa[:end]);rows=dict(old_rows);extra=payload(na,new_rows,ADDED)
    rows[ADDED]=(len(result),len(extra),0);names[ADDED]=nn[ADDED];result.extend(extra)
    directory=len(result);result.extend(world.pack_arc_footer(rows,names,directory));struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,rows)
    need(all(rows[k]==v for k,v in old_rows.items()) and result[4:end]==oa[4:end],'prior QuickData offsets changed')
    particles=later['PclEffects'];original_particles=p['PclEffects'];pa=expanded['PCLEFFEC.ARC']
    world.parse_arc_footer(pa,particles)
    need(len(particles)==346 and len(original_particles)==310 and all(particles.get(k)==v for k,v in original_particles.items()) and
         all(v[0]>=639347 for k,v in particles.items() if k not in original_particles),'particle inventory')
    final=[(g,rows if g=='QuickDatas' else particles if g=='PclEffects' else r) for g,r in base]
    index=world.pack_index(final);need(world.parse_index(index)==final,'normalized index roundtrip')
    return {'index.ind':index,'QUICKDAT.ARC':bytes(result),'PCLEFFEC.ARC':pa}


def admit(candidate,pc_data,base,world_rows=None):
    """Validate the normalized generation against original PC and optional world rows."""
    raw=read_candidate(Path(candidate),NORMALIZED);g=world.parse_index(raw['index.ind']);p=dict(base);q=dict(g)
    need(list(p)==list(q) and all(q[name]==p[name] for name in p if name not in GROUPS),'unrelated normalized index mutation')
    for group,filename,count in (('QuickDatas','QUICKDAT.ARC',2345),('PclEffects','PCLEFFEC.ARC',346)):
        orig=p[group];rows=q[group];arc=raw[filename]
        need(len(rows)==count and all(rows.get(k)==v for k,v in orig.items()),'normalized original offsets: '+group)
        world.parse_arc_footer(arc,rows)
    original=pinned(Path(pc_data)/'QUICKDAT.ARC',ORIGINAL_QUICK,world.ARC_LIMIT)
    end,names=world.parse_arc_footer(original,p['QuickDatas']);native=raw['QUICKDAT.ARC']
    _,native_names=world.parse_arc_footer(native,q['QuickDatas'])
    need(original[4:end]==native[4:end] and all(native_names[k]==v for k,v in names.items()),'normalized original QuickData bytes')
    if world_rows is not None:
        need(len(world_rows)==2344 and q['QuickDatas'].keys()-world_rows.keys()=={ADDED} and
             all(q['QuickDatas'].get(k)==v for k,v in world_rows.items()),'normalized candidate is not a superset of world QuickData')
    # The original particle standalone directory was unavailable when the
    # archive was recovered. Check every indexed payload against authentic
    # embedded copies; timestamps in the regenerated directory are new.
    sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
    from pc_dataset_codec import decode
    seen=set();pa=raw['PCLEFFEC.ARC'];path=Path(pc_data)/'DATASETS.ARC'
    need(path.is_file() and not path.is_symlink(),'original particle witness datasets')
    with path.open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as ds:
        need(sha(ds)==PC_DATASETS,'original particle witness identity');world.parse_arc_footer(ds,p['Datasets'])
        for k in p['Datasets']:
            _,groups=decode(payload(ds,p['Datasets'],k),'<',p,k)
            for _,group,records in groups:
                if group=='PclEffects':
                    for rid,data in records:
                        need(data==payload(pa,q[group],rid),'original particle payload changed');seen.add(rid)
    need(seen==set(p['PclEffects']),'original particle witness coverage')
    return g,dict(GROUPS),dict(NORMALIZED)


def prepare(pc_index,pc_quick,old,expanded,out):
    pc_index,pc_quick,old,expanded,out=map(lambda p:Path(p).resolve(),(pc_index,pc_quick,old,expanded,out))
    root=Path(__file__).resolve().parents[3]
    need(not out.exists() and all(out!=p and p not in out.parents and out not in p.parents for p in (root,pc_index,pc_quick,old,expanded)),'private new output required')
    data=normalize(pinned(pc_index,world.SHA256_PC_INDEX,world.INDEX_LIMIT),pinned(pc_quick,ORIGINAL_QUICK,world.ARC_LIMIT),read_candidate(old,OLD),read_candidate(expanded,EXPANDED))
    report={'format':'HulkPC-world-compatible-breakable-particle-v1','files':{n:sha(b) for n,b in data.items()},'quickdatas':2345,'particles':346,'previous_quickdata_offsets_preserved':True,'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';dst=stage/'Data';dst.mkdir(parents=True)
        for n,b in data.items():(dst/n).write_bytes(b)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('pc-index','pc-quick','old','expanded','out'):p.add_argument('--'+n,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.pc_index,a.pc_quick,a.old,a.expanded,a.out),indent=2))
