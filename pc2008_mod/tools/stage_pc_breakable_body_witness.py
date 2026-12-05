#!/usr/bin/env python3
"""Additional private rigid BreakableData generation using exact body witnesses.

Original x86 surface reader consumes eight outer words before dispatching
the independent class/body deserializer. Preserve those source words;
do not require them to identify a material body. All authored nontexture
body bytes must still match a real original witness, with unique native
texture-slot routing and an existing exact vertex recipe. This is a
legacy PC compatibility candidate, not proof of original Xbox shading.
"""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import tempfile

import audit_pc_world_witnesses as ev
import breakable_codec as qd
from audit_model_material_layout import PINS, need, sha
from pc_material_texture_route import make_texture_route
from stage_pc_breakable_rigid_models import (XB_QD, inventory, material,
    family, vertex_routes, serialize, append)
from stage_pc_breakable_archive import xbox_names
from stage_hd_priority_generation import groups, packidx, footer
from stage_pc_breakable_havok_aliases import OUTPUT as PHYSICS_PINS

BASE_MODELS='9d8ff4a0ad127b29f77fa7bc94b7514e22f160550d97583451b67424f42683b8'
OUTPUT={
    'index.ind':'292e85c570966764b9d503137aeca65c3b84962d38b31f9771ea0fdfec60f63f',
    'MODELS.ARC':'3274d575cbc96e32c6744456c6551a27ee56cb8c6ca8c1580b94f86dcc5eca34',
    'QUICKDAT.ARC':'0630bed4963088ecb2044e637e60d7ae386541644ec3801ef1cbaa6c1574703a',
}
TARGETS={0x083a4a30,0x2139e53a,0x355d4f3e,0x787f16fc,0x8988a5d2,0x8e92198f,
         0x9022d171,0xa9afedb4,0xde0a0831,0xe4a54bdf,0xe612b0e2,0xf0b25d9a}


def body_family(raw,m):
    w,b,t=material(raw,m,'>')
    return w[10],b[:8],len(m['texture_ids']),t


def body_routes(pc,xb,pa,xa,p,x):
    routes=defaultdict(set);witnesses=defaultdict(set)
    for k in sorted(p.keys()&x.keys()):
        pr=ev.record(pa,pc['Models'],k);xr=ev.record(xa,xb['Models'],k)
        for m in x[k][2]:
            for n in p[k][2]:
                if m['name'].lower()!=n['name'].lower():continue
                bw,_,bt=material(pr,n,'<')
                try:route=make_texture_route(tuple(m['texture_ids']),tuple(n['texture_ids']),bt)
                except ValueError:continue
                key=body_family(xr,m)
                routes[key].add((bw[10],route,b''))
                witnesses[key].add(k)
    return routes,witnesses


def build(exe,pc_index,pc_models,pc_metadata,xb_index,xb_models,xb_metadata,
          xb_quickdatas,base_models,physics_base,out):
    inputs=[p.resolve() for p in (exe,pc_index,pc_models,pc_metadata,xb_index,
               xb_models,xb_metadata,xb_quickdatas,base_models,physics_base)]
    root=Path(__file__).resolve().parents[2];out=out.resolve()
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents
         for p in (root,*inputs)),'fresh private output required')
    need(not any((p/'HULK.EXE').exists() or (p/'Hulk.exe').exists() for p in out.parents),'not a game directory')
    image,pi,pa,pmd,xi,xa,xmd,xq,ba=[p.read_bytes() for p in inputs[:-1]]
    need(tuple(map(sha,(image,pi,pa,xi,xa)))==tuple(PINS[k] for k in
         ('pc_exe','pc_index','pc_models','xb_index','xb_models')),'original image/model identity')
    need(tuple(map(sha,(pmd,xmd,xq)))==(qd.PINS['<'][2],qd.PINS['>'][2],XB_QD),'original metadata/QuickData identity')
    def code(a,b):return image[a-0x401000+0x200:b-0x401000+0x200]
    need(sha(code(0x5b37c5,0x5b3838))=='0056b6bce45d156330085b00e29d1282992af50ffdd513a570862f92de5e2cc5' and
         sha(code(0x5c6b82,0x5c6c4c))=='b2b8df254c8393a5ce99971043a8c66cb445ace66aa3c62bfbb9a8cb7b5b9888',
         'native separate surface/body reader')
    bi,bq,bh=[(physics_base/n).read_bytes() for n in ('index.ind','QUICKDAT.ARC','HAVOKS.ARC')]
    need(sha(ba)==BASE_MODELS and all(sha(b)==PHYSICS_PINS[n] for n,b in
         zip(('index.ind','QUICKDAT.ARC','HAVOKS.ARC'),(bi,bq,bh))),'pinned previous generation')
    pc=ev.groups(pi,'<');xb=ev.groups(xi,'>');old=groups(bi);new=dict(old)
    for data,g in ((pa,pc['Models']),(xa,xb['Models']),(pmd,pc['QDMetadatas']),
                   (xmd,xb['QDMetadatas']),(xq,xb['QuickDatas'])):ev.checked_arc(data,g)
    for data,g in ((ba,'Models'),(bq,'QuickDatas'),(bh,'Havoks')):footer(data,old[g])
    ps={cl:qd.schema(ev.record(pmd,pc['QDMetadatas'],k),'<',cl) for cl,k in qd.META.items()}
    xs={cl:qd.schema(ev.record(xmd,xb['QDMetadatas'],k),'>',cl) for cl,k in qd.META.items()}
    need(ps==xs,'metadata schema mismatch')
    names=xbox_names(xq,xb['QuickDatas']);records={};missing=set();before=set()
    for k in sorted(xb['QuickDatas']):
        raw=ev.record(xq,xb['QuickDatas'],k)
        try:h,d,fix,string=qd.envelope(raw,'>')
        except ValueError:continue
        if 0 not in fix or string(fix[0])!=qd.PREFIX+b'Data':continue
        payload,refs,counts=qd.convert(raw,'>','<',xb,ps)
        need(qd.convert(payload,'<','>',xb,ps)==(raw,refs,counts),'source QuickData roundtrip')
        absent={(g,i) for g,i in refs if i not in old[g]}
        need(all(g=='Models' for g,i in absent),'nonmodel dependency')
        missing.update(i for g,i in absent)
        if not absent:before.add(k)
        records[k]=(raw,payload,refs,counts)
    need((len(records),len(before),len(missing))==(818,162,1154),'base corpus')
    p=inventory(pc,pa,'<');x=inventory(xb,xa,'>')
    bodies,witnesses=body_routes(pc,xb,pa,xa,p,x)
    layouts=vertex_routes(pc,xb,pa,xa,p,x)
    additions={};geometry=Counter();physics=Counter();audit=[]
    for k in sorted(missing):
        raw=ev.record(xa,xb['Models'],k);ms=x[k][2]
        if not all(len(bodies.get(body_family(raw,m),()))==1 for m in ms):continue
        routes={family(raw,m):bodies[body_family(raw,m)] for m in ms}
        try:payload,st,ph=serialize(raw,k,xb,old,routes,layouts)
        except ValueError:continue
        name=x[k][0].encode('ascii');additions[k]=(name,payload);geometry.update(st);physics.update(ph)
        audit.append(dict(id=f'{k:08x}',name=name.decode('ascii'),source_sha256=sha(raw),
            native_sha256=sha(payload),geometry=st,collision=ph,
            material_witnesses=sorted({f'{w:08x}' for m in ms for w in witnesses[body_family(raw,m)]})))
    need(set(additions)==TARGETS and geometry=={'meshes':66,'vertices':4429,'indices':8403} and
         physics=={'blocks':11,'primitive_bytes':14664,'primitives':2210,'offsets':13046,
                   'branches':719,'leaves':2709,'vertices':4277,'ranges':64,'vectors':0},
         'additional model corpus')
    ma,new['Models']=append(ba,old['Models'],additions)
    after={k for k,(_,_,refs,_) in records.items() if all(i in new[g] for g,i in refs)}
    need(after-before=={0x6452f01b} and len(after)==163,'new closure')
    qadd={}
    for k in after-before:
        raw,payload,refs,counts=records[k]
        need(k not in old['QuickDatas'] and qd.convert(payload,'<','>',new,ps)==(raw,refs,counts),'new native QuickData')
        qadd[k]=(names[k],payload)
    qa,new['QuickDatas']=append(bq,old['QuickDatas'],qadd);idx=packidx(new)
    need(all(new[g]==old[g] for g in old if g not in ('Models','QuickDatas')) and
         groups(idx)==new and (len(new['Models']),len(new['QuickDatas']),len(new['Havoks']))==(2233,2382,1746),
         'unrelated generation change')
    for k in after:
        native=ev.record(qa,new['QuickDatas'],k);converted=qd.convert(native,'<','>',new,ps)
        need(converted is not None and qd.convert(converted[0],'>','<',new,ps)[0]==native,'actual native closure')
    left={i for _,_,refs,_ in records.values() for g,i in refs if i not in new[g]}
    need(len(left)==1142,'remaining models')
    files={'index.ind':idx,'MODELS.ARC':ma,'QUICKDAT.ARC':qa}
    need({n:sha(b) for n,b in files.items()}==OUTPUT,'exact output pins')
    report=dict(format='HulkPC-body-witness-breakable-candidate-v1',base_index=sha(bi),
        base_models=sha(ba),base_quickdatas=sha(bq),new_models=len(additions),new_quickdata=len(qadd),
        source_records=818,source_direct_closure=163,actual_native_direct_closure_for_source_closed=163,
        remaining_records=655,remaining_unique_models=1142,geometry=dict(geometry),collision=dict(physics),
        records=audit,newly_closed=[f'{k:08x}' for k in sorted(after-before)],
        files={n:dict(bytes=len(v),sha256=sha(v)) for n,v in files.items()},
        runtime_verified=False,installation_approved=False)
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';stage.mkdir()
        for n,b in files.items():(stage/n).write_bytes(b)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n')
        need(not out.exists(),'output already exists');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','pc-index','pc-models','pc-metadata','xb-index','xb-models',
              'xb-metadata','xb-quickdatas','base-models','physics-base','out'):
        p.add_argument('--'+n,type=Path,required=True)
    print(json.dumps(build(**vars(p.parse_args())),indent=2))
