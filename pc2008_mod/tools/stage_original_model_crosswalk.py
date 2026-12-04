#!/usr/bin/env python3
"""Recover exact-name and diffuse-owner surface pairs. No live shader activation."""
import argparse
import re
import struct
import zlib
from pathlib import Path
from audit_model_material_layout import PINS, need, sha, surfaces, evidence

TARGET_INDEX='c11276fbd2adb393b5e4528fe754e454ac6aa274bd204a0cbe9f751a7a59c6e2'
TARGET_MODELS='4dd4ce01888e9d33f10de65a89333d2c472aa35760f109ff5f83c04fc563a9f1'
OUTPUT='bacbe040efe19332e2cb30100911b4bc3ae4491577c393270a58596e095d0410'

def build(pc_index,pc_models,xb_index,xb_models,target_index,target_models):
    source={'pc_index':pc_index,'pc_models':pc_models,'xb_index':xb_index,'xb_models':xb_models}
    need(all(sha(v)==PINS[k] for k,v in source.items()),'original model inputs')
    need(sha(target_index)==TARGET_INDEX and sha(target_models)==TARGET_MODELS,'Category 8 inputs')
    p=evidence.groups(pc_index,'<');x=evidence.groups(xb_index,'>');g=evidence.groups(target_index,'<')
    for arc,idx in ((pc_models,p),(xb_models,x),(target_models,g)):evidence.checked_arc(arc,idx['Models'])
    rows=[]
    for key in sorted(g['Models'].keys()&x['Models'].keys()):
        pr=evidence.record(target_models,g['Models'],key);xr=evidence.record(xb_models,x['Models'],key)
        pn,_,pm=surfaces(pr,key,'<',g['Textures']);xn,_,xm=surfaces(xr,key,'>',x['Textures'])
        if pn.upper()!=xn.upper() or zlib.crc32(pn.upper().encode('ascii'))!=key:continue
        for i,a in enumerate(pm):
            if not a['texture_ids']:continue
            b=[(j,b) for j,b in enumerate(xm) if b['name'].upper()==a['name'].upper()]
            if len(b)!=1 or sum(t['name'].upper()==a['name'].upper() for t in pm)!=1:continue
            j,b=b[0]
            if b['class_crc32'] not in (0x4d82b383,0x2d7fc44c):continue
            if a['texture_ids'][0]!=b['texture_ids'][0] or not re.fullmatch('[A-Za-z_][A-Za-z0-9_]*',a['name']):continue
            need(key in p['Models'] and pr==evidence.record(pc_models,p['Models'],key),'original PC model changed')
            # Only ASCII names with no numeric prefix or punctuation requiring
            # the additional native hash transformations are admitted here.
            rows.append((key,i,j,zlib.crc32(a['name'].upper().encode('ascii')),a['material_key'],b['material_key'],
                         a['texture_ids'][0],a['class_crc32'],b['class_crc32']))
    need(len(rows)==39 and len({r[0] for r in rows})==34,'surface pair census')
    result=b'HSM3OWN1'+struct.pack('<II',1,len(rows))+b''.join(struct.pack('<9I',*r) for r in rows)
    need(sha(result)==OUTPUT,'exact output identity')
    return result

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('pc-index','pc-models','xb-index','xb-models','target-index','target-models','out'):
        p.add_argument('--'+name,type=Path,required=True)
    a=p.parse_args();out=a.out.resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and out!=root and root not in out.parents,'fresh private output required')
    names=('pc_index','pc_models','xb_index','xb_models','target_index','target_models')
    data=build(*(getattr(a,name).read_bytes() for name in names))
    with out.open('xb') as f:f.write(data)
