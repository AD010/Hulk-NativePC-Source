#!/usr/bin/env python3
"""Audit exact sequential mesh ownership and geometry conversion coverage."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import tempfile

import audit_pc_world_witnesses as evidence
from audit_model_material_layout import surfaces, PINS, need
from model_mesh_groups import read, invalid_half, EXPECTED_BAD
from stage_sm3_geometry import decode

KEYS=('pc_index','pc_models','xb_index','xb_models')


def audit(paths,out):
    paths={k:Path(paths[k]).resolve() for k in KEYS};out=Path(out).resolve()
    root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents
                                 for p in (root,*paths.values())), 'private new output required')
    raw={k:p.read_bytes() for k,p in paths.items()}
    need(all(hashlib.sha256(raw[k]).hexdigest()==PINS[k] for k in KEYS),'original model generation identity')
    result={};bad={}
    for label,order in (('pc','<'),('xb','>')):
        g=evidence.groups(raw[label+'_index'],order);arc=raw[label+'_models'];evidence.checked_arc(arc,g['Models'])
        counts=Counter();layouts=Counter();models=[]
        for key in sorted(g['Models']):
            source=evidence.record(arc,g['Models'],key)
            name,start,materials=surfaces(source,key,order,g['Textures'])
            end,groups=read(source,start,order,len(materials))
            counts['models']+=1;counts['groups']+=len(groups)
            counts['empty_groups']+=sum(not group['meshes'] for group in groups)
            for group in groups:
                for mesh in group['meshes']:
                    counts['meshes']+=1;counts['vertices']+=mesh['vertices'];counts['indices']+=mesh['indices']
                    counts['paletted_meshes']+=bool(mesh['bone_palette']);counts['palette_entries']+=len(mesh['bone_palette'])
                    layouts[mesh['declaration']]+=1
                    if order=='>':
                        at=mesh['source_offset']
                        try:
                            decoded=decode(source,at)
                        except ValueError as exc:
                            need(str(exc)=='nonfinite attribute' and (key,at) in EXPECTED_BAD,'unexpected mesh decode rejection')
                            actual=invalid_half(source,mesh)
                            need(actual==EXPECTED_BAD[key,at],'original rejected HALF lane census')
                            mesh['conversion_rejection']='source_half_infinity'
                            mesh['nonfinite_components']=actual;bad[key,at]=actual
                        else:
                            need(decoded[:4]==(mesh['vertex_end'],bytes.fromhex(mesh['declaration']),mesh['vertices'],mesh['indices']), 'decoder/group extent mismatch')
                            counts['native_decoded']+=1
            models.append({'id':key,'name':name,'source_sha256':hashlib.sha256(source).hexdigest(),
                           'material_end':start,'mesh_groups_end':end,'opaque_footer_bytes':len(source)-end,'groups':groups})
        result[label]={'counts':dict(counts),'layouts':dict(layouts),'models':models}
    need(result['pc']['counts']=={'models':1823,'groups':2671,'empty_groups':63,'meshes':4578,'vertices':512257,
          'indices':1247046,'paletted_meshes':501,'palette_entries':3154},'PC mesh census drift')
    need(result['xb']['counts']['models']==4174 and result['xb']['counts']['groups']==11265 and
         result['xb']['counts']['empty_groups']==450 and result['xb']['counts']['meshes']==17143 and
         result['xb']['counts']['native_decoded']==17140 and result['xb']['counts']['paletted_meshes']==733 and
         result['xb']['counts']['palette_entries']==4650 and bad==EXPECTED_BAD,'Xbox mesh census drift')
    report={'format':'HulkPC-sequential-mesh-groups-v1','source_pins':{k:PINS[k] for k in KEYS},**result,
            'complete_model_footer_verified':False,'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';stage.mkdir();(stage/'catalog.json').write_text(json.dumps(report,separators=(',',':'))+'\n');stage.rename(out)
    return {k:result[k]['counts'] for k in result}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in KEYS:p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    p.add_argument('--out',type=Path,required=True);a=p.parse_args()
    print(json.dumps(audit(vars(a),a.out),indent=2))
