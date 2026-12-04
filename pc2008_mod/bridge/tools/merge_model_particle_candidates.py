#!/usr/bin/env python3
"""Join pinned authored-empty models and normalized particles/QuickData.

This is a three-archive offline candidate, not a full game or installable mod.
The original models are not replaced with synthetic meshless placeholders.
"""
import argparse
import hashlib
import json
from pathlib import Path
import tempfile

import build_hulk_pc_bridge as world
from merge_breakable_particles import NORMALIZED, GROUPS, pinned, read_candidate, need

MODELS={'MODELS.ARC':'019277d3790d5d56b3cb253c90d7cf0d8c194db89e7a299293ff8bdc525dc8dd',
        'index.ind':'f5a069d3ac2da624027bdb6ffa3c3829c046799c52f2320a42800f9c629e04a3'}


def merge(base, models, particles):
    """Disjoint group merge with complete index and ARC directory validation."""
    generations=((models,{'Models':'MODELS.ARC'}),(particles,GROUPS))
    original=dict(world.parse_index(base));result=dict(original);seen=set();archives={}
    for files,selected in generations:
        rows=dict(world.parse_index(files['index.ind']))
        need(list(rows)==list(original) and not seen.intersection(selected),'index generation overlap/order')
        need(all(rows[g]==original[g] for g in original if g not in selected),'unrelated index mutation')
        for group,filename in selected.items():
            need(all(rows[group].get(k)==v for k,v in original[group].items()),'original resource offsets changed: '+group)
            world.parse_arc_footer(files[filename],rows[group]);archives[filename]=files[filename];result[group]=rows[group]
        seen.update(selected)
    need({g:len(result[g]) for g in seen}=={'Models':2096,'QuickDatas':2345,'PclEffects':346},'merged inventory')
    groups=list(result.items());index=world.pack_index(groups)
    need(world.parse_index(index)==groups,'merged index roundtrip')
    archives['index.ind']=index;return archives


def prepare(pc_index,models,particles,out):
    pc_index,models,particles,out=map(lambda p:Path(p).resolve(),(pc_index,models,particles,out))
    root=Path(__file__).resolve().parents[3]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,pc_index,models,particles)),'private new output required')
    result=merge(pinned(pc_index,world.SHA256_PC_INDEX,world.INDEX_LIMIT),read_candidate(models,MODELS),read_candidate(particles,NORMALIZED))
    report={'format':'HulkPC-model-particle-quickdata-candidate-v1','files':{n:hashlib.sha256(b).hexdigest() for n,b in result.items()},'models':2096,'quickdatas':2345,'particles':346,'new_meshless_models':273,'complete_resource_graph_verified':False,'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        for name,payload in result.items():(data/name).write_bytes(payload)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('pc-index','models','particles','out'):p.add_argument('--'+name,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.pc_index,a.models,a.particles,a.out),indent=2))
