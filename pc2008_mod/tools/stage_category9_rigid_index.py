#!/usr/bin/env python3
"""Merge the two verified independent index updates, without repacking model bytes.

Category 9 changes Textures/Datasets only; the 162-closure candidate changes
Models/QuickDatas only. All four changed ARC payloads are independently pinned.
No automatic installation, no runtime verification claim.
"""
import argparse
import json
from pathlib import Path
import tempfile
from stage_hd_priority_generation import groups, packidx, footer, sha, need

BASE8='c11276fbd2adb393b5e4528fe754e454ac6aa274bd204a0cbe9f751a7a59c6e2'
BASE9='3ae54add63c96093ab2c4a1fc2dc55d7782d512e3650ded3e7f0133c780607ce'
RIGID='b681c586b939658831d993ad9c3ffc94d953976645329eb7291ac37a6a6e6ebc'
MODELS='9d8ff4a0ad127b29f77fa7bc94b7514e22f160550d97583451b67424f42683b8'
QUICK='a178b18ca3144d233748ad8c6864efca17dfa23446117a3b65501b4298f9c220'

def merge(base8,base9,rigid,models,quick):
    need((sha(base8),sha(base9),sha(rigid),sha(models),sha(quick))==
         (BASE8,BASE9,RIGID,MODELS,QUICK),'input generation identity')
    a,b,c=map(groups,(base8,base9,rigid))
    need(list(a)==list(b)==list(c),'index group order')
    need({k for k in a if a[k]!=b[k]}=={'Textures','Datasets'},'HD group delta')
    need({k for k in a if a[k]!=c[k]}=={'Models','QuickDatas'},'rigid group delta')
    need(len(a['Models'])==2117 and len(c['Models'])==2221 and
         len(a['QuickDatas'])==2353 and len(c['QuickDatas'])==2381,'record census')
    for k in ('Models','QuickDatas'):
        need(all(c[k].get(i)==row for i,row in a[k].items()),'base record extent changed')
    footer(models,c['Models']);footer(quick,c['QuickDatas'])
    merged={k:c[k] if k in ('Models','QuickDatas') else b[k] for k in a}
    result=packidx(merged)
    need(groups(result)==merged,'merged index readback')
    return result

def build(base8,base9,rigid,models,quick,out):
    paths=[Path(p).resolve() for p in (base8,base9,rigid,models,quick)]
    out=Path(out).resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and out!=root and root not in out.parents and
         all(out!=p and out not in p.parents and p not in out.parents for p in paths),
         'fresh private output required')
    result=merge(*(p.read_bytes() for p in paths))
    report=dict(format='HulkPC-category9-rigid-index-v1',index_sha256=sha(result),
                models_sha256=MODELS,quickdata_sha256=QUICK,
                models=2221,quickdata=2381,textures=7305,datasets=995,
                source_direct_dependency_closure=162,source_breakable_total=818,
                runtime_verified=False,installation_approved=False)
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';stage.mkdir()
        (stage/'index.ind').write_bytes(result)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
        stage.rename(out)
    return report

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('base8','base9','rigid','models','quick','out'):
        p.add_argument('--'+name,type=Path,required=True)
    print(json.dumps(build(**vars(p.parse_args())),indent=2))
