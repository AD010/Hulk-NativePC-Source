#!/usr/bin/env python3
"""Build exact-topology PC/USA mesh ownership candidates from existing Category 8.
No shader equivalence, live ownership or installation is inferred from this table.
"""
import argparse
from collections import Counter, defaultdict
from pathlib import Path
import re
import struct
import zlib
from audit_model_material_layout import PINS, need, sha, surfaces, evidence
from model_mesh_groups import read
from audit_model_vertex_witnesses import topology

TARGET_INDEX='c11276fbd2adb393b5e4528fe754e454ac6aa274bd204a0cbe9f751a7a59c6e2'
TARGET_MODELS='4dd4ce01888e9d33f10de65a89333d2c472aa35760f109ff5f83c04fc563a9f1'
OUTPUT='a139db0617ec7666362677b72cf8cc5e3f94126478f0aa5df14f1044d0e65599'

def build(pc_index,pc_models,xb_index,xb_models,target_index,target_models):
    original=dict(pc_index=pc_index,pc_models=pc_models,xb_index=xb_index,xb_models=xb_models)
    need(all(sha(v)==PINS[k] for k,v in original.items()),'original model identities')
    need(sha(target_index)==TARGET_INDEX and sha(target_models)==TARGET_MODELS,'target model identities')
    p=evidence.groups(pc_index,'<');x=evidence.groups(xb_index,'>');t=evidence.groups(target_index,'<')
    for data,g in ((pc_models,p),(xb_models,x),(target_models,t)):evidence.checked_arc(data,g['Models'])
    rows=[];counts=Counter()
    for key in sorted(t['Models'].keys()&x['Models'].keys()):
        pr=evidence.record(target_models,t['Models'],key);xr=evidence.record(xb_models,x['Models'],key)
        pn,pe,pm=surfaces(pr,key,'<',t['Textures']);xn,xe,xm=surfaces(xr,key,'>',x['Textures'])
        if pn.upper()!=xn.upper() or zlib.crc32(pn.upper().encode('ascii'))!=key:continue
        _,pg=read(pr,pe,'<',len(pm));_,xg=read(xr,xe,'>',len(xm))
        old=key in p['Models'] and pr==evidence.record(pc_models,p['Models'],key)
        lookup=defaultdict(list)
        def identity(raw,group,mesh,order):
            a,b=topology(raw,mesh,order)
            return (group['group_id'],mesh['vertices'],mesh['indices'],tuple(mesh['bone_palette']),sha(a),sha(b))
        for g in xg:
            for m in g['meshes']:lookup[identity(xr,g,m,'>')].append((g,m))
        for g in pg:
            for m in g['meshes']:
                hits=lookup[identity(pr,g,m,'<')]
                if len(hits)!=1:continue
                gg,mm=hits[0];i,j=m['material_index'],mm['material_index'];a,b=pm[i],xm[j]
                need(topology(pr,m,'<')==topology(xr,mm,'>'),'topology bytes')
                counts['topo']+=1
                if a['name'].upper()!=b['name'].upper() or not re.fullmatch('[A-Za-z_][A-Za-z0-9_]*',a['name']):continue
                counts['name']+=1
                ids,xids=a['texture_ids'],b['texture_ids']
                if not ((not ids and not xids) or (ids and xids and ids[0]==xids[0] and all(xids.count(v)==1 for v in ids))):continue
                counts['texture']+=1;counts['old' if old else 'converted']+=1
                rows.append((key,i,j,zlib.crc32(a['name'].upper().encode('ascii')),a['material_key'],b['material_key'],
                             a['class_crc32'],b['class_crc32'],g['group_index'],m['mesh_index'],gg['group_index'],mm['mesh_index'],
                             m['vertices'],m['indices']//3))
    need(counts=={'topo':559,'name':534,'texture':243,'old':226,'converted':17} and
         len({v[0] for v in rows})==210 and len({v[:2] for v in rows})==218 and len({v[7] for v in rows})==9,'mesh census')
    rows.sort(key=lambda r:(r[0],r[8],r[9]))
    need(len({(r[0],r[8],r[9]) for r in rows})==243,'duplicate PC mesh owner')
    out=b'HSM3OWN2'+struct.pack('<II',2,len(rows))+b''.join(struct.pack('<14I',*r) for r in rows)
    need(sha(out)==OUTPUT,'exact bank identity')
    return out

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    keys=('pc_index','pc_models','xb_index','xb_models','target_index','target_models')
    for k in (*keys,'out'):p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    a=p.parse_args();out=a.out.resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and out!=root and root not in out.parents and all(out!=getattr(a,k).resolve() for k in keys),'fresh private output required')
    data=build(*(getattr(a,k).read_bytes() for k in keys))
    out.parent.mkdir(parents=True,exist_ok=True)
    with out.open('xb') as f:f.write(data)
    print('243 mesh candidates, 218 surfaces, 210 models, 9 Xbox classes; no live draw verification')
