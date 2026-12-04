#!/usr/bin/env python3
"""Normalize the expanded particle/QuickData candidate to the older world layout.

The six previously admitted BreakableData offsets must survive unchanged.
Only the seventh verified record is appended. No installation is authorized.
"""
import argparse
import hashlib
import json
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
