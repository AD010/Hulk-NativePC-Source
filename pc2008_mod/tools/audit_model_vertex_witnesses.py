#!/usr/bin/env python3
"""Recover exact shared topology witnesses and compare native vertex lanes.

Only same model ID, material name, position bytes and ordered index bytes
qualify. Layout observations are not a material/shader or runtime admission.
"""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import struct

import numpy as np
import audit_pc_world_witnesses as evidence
from audit_model_material_layout import surfaces, PINS, need
from model_mesh_groups import read

KEYS=('pc_index','pc_models','xb_index','xb_models')


def sha(raw):return hashlib.sha256(raw).hexdigest()


def lanes(raw,mesh,order,dtype,components,offset):
    t=np.dtype(order+dtype)
    need(0<=offset and offset+components*t.itemsize<=mesh['source_stride'],'vertex lane extent')
    return np.ndarray((mesh['vertices'],components),dtype=t,buffer=raw,
                      offset=mesh['vertex_offset']+offset,strides=(mesh['source_stride'],t.itemsize))


def topology(raw,mesh,order):
    p=lanes(raw,mesh,order,'f4',3,0).astype('<f4').tobytes()
    i=np.frombuffer(raw,dtype=order+'u2',offset=mesh['index_offset'],count=mesh['indices']).astype('<u2').tobytes()
    return p,i


def fields(raw,mesh,order):
    declaration=bytes.fromhex(mesh['declaration']);at=0;result={}
    for i in range(0,len(declaration),4):
        t,u,j=declaration[i:i+3]
        end=declaration[i+3] if i+3<len(declaration) else mesh['source_stride']
        if order=='>' and i+4==len(declaration):
            # The Xbox ordinal is not a PC UV semantic witness.
            need((t,u,end)==(0,5,0),'Xbox ordinal declaration');break
        width=end-at;need(width>0 and end<=mesh['source_stride'],'declaration field extent')
        key=(u,j);need(key not in result,'duplicate vertex semantic')
        if order=='>' and t==0x2e:
            need(width==8,'HALF4 field width');result[key]=('half',lanes(raw,mesh,order,'f2',4,at))
        elif order=='<' and t==3:
            need(width==16,'FLOAT4 field width');result[key]=('float',lanes(raw,mesh,order,'f4',4,at))
        elif (order=='>' and t in (0x10,0x11)) or (order=='<' and t in (4,5)):
            need(width==4,'packed field width');result[key]=('bytes',lanes(raw,mesh,order,'u1',4,at))
        elif i==0:
            need(t==2 and key==(0,0) and width==12,'position field')
        else:raise ValueError('unwitnessed vertex field')
        at=end
    return result


def compare(pc,pm,xb,xm):
    p=fields(pc,pm,'<');x=fields(xb,xm,'>');rows=[]
    for key,(kind,value) in sorted(p.items()):
        row={'usage':key[0],'index':key[1],'pc_type':kind}
        if key not in x:
            row.update(source_absent=True,constant=bool(np.all(value==value[0])))
            if row['constant']:row['value']=value[0].tolist()
        else:
            xtype,source=x[key];row['xbox_type']=xtype
            if kind=='bytes' and xtype=='bytes':
                row.update(byte_equal=bool(np.array_equal(value,source)),
                           reverse_byte_equal=bool(np.array_equal(value,source[:,::-1])))
            elif kind=='float' and xtype=='half':
                need(np.isfinite(value).all() and np.isfinite(source).all(),'matched UV contains nonfinite values')
                row.update(float_equal=bool(np.array_equal(value,source.astype('<f4'))),
                           half_quantized_equal=bool(np.array_equal(value.astype('>f2').view('>u2'),source.view('>u2'))),
                           max_absolute_error=float(np.max(np.abs(value-source.astype('<f4')))))
        rows.append(row)
    return rows


def meshes(raw,key,index,order):
    _,start,materials=surfaces(raw,key,order,index['Textures'])
    _,groups=read(raw,start,order,len(materials))
    return materials,[(group,mesh) for group in groups for mesh in group['meshes']]


def audit(paths):
    raw={k:Path(paths[k]).read_bytes() for k in KEYS}
    need(all(sha(raw[k])==PINS[k] for k in KEYS),'original model generation identity')
    p=evidence.groups(raw['pc_index'],'<');x=evidence.groups(raw['xb_index'],'>')
    pc=raw['pc_models'];xb=raw['xb_models'];evidence.checked_arc(pc,p['Models']);evidence.checked_arc(xb,x['Models'])
    records=[];layouts=Counter();class_layouts=defaultdict(set);stats=Counter()
    for key in sorted(p['Models'].keys()&x['Models'].keys()):
        pr=evidence.record(pc,p['Models'],key);xr=evidence.record(xb,x['Models'],key)
        pm,pg=meshes(pr,key,p,'<');xm,xg=meshes(xr,key,x,'>')
        candidates=defaultdict(list)
        for group,mesh in pg:
            pos,idx=topology(pr,mesh,'<')
            candidates[(sha(pos),sha(idx),pm[mesh['material_index']]['name'])].append((group,mesh))
        for group,mesh in xg:
            pos,idx=topology(xr,mesh,'>');mat=xm[mesh['material_index']]
            found=candidates[(sha(pos),sha(idx),mat['name'])]
            if len(found)!=1:continue
            pg0,pmesh=found[0];pmat=pm[pmesh['material_index']]
            need(topology(pr,pmesh,'<')==(pos,idx),'shared topology hash collision')
            comparisons=compare(pr,pmesh,xr,mesh)
            class_layouts[mesh['declaration'],mat['class_crc32']].add((pmesh['declaration'],pmat['class_crc32']))
            layouts[mesh['declaration'],pmesh['declaration']]+=1
            stats['pairs']+=1;stats['vertices']+=mesh['vertices']
            for row in comparisons:
                if row['usage']==3 and row.get('reverse_byte_equal') is True:stats['normal_reversed_pairs']+=1
                if row['usage']==10 and row.get('reverse_byte_equal') is True:stats['color_reversed_pairs']+=1
            records.append({'model':key,'material':mat['name'],'pc_class':pmat['class_crc32'],'xbox_class':mat['class_crc32'],
                            'pc_offset':pmesh['source_offset'],'xbox_offset':mesh['source_offset'],
                            'pc_group_id':pg0['group_id'],'xbox_group_id':group['group_id'],
                            'pc_decl':pmesh['declaration'],'xbox_decl':mesh['declaration'],
                            'position_sha256':sha(pos),'index_sha256':sha(idx),'vertices':mesh['vertices'],
                            'pc_palette':pmesh['bone_palette'],'xbox_palette':mesh['bone_palette'],
                            'lanes':comparisons})
    need(stats['pairs']==530 and len(layouts)==12,'shared topology corpus drift')
    return {'format':'HulkPC-shared-vertex-witnesses-v1','source_pins':{k:PINS[k] for k in KEYS},
            'counts':dict(stats),'layout_pairs':[{'xbox':a,'pc':b,'pairs':n} for (a,b),n in sorted(layouts.items())],
            'class_layouts':[{'xbox_decl':a,'xbox_class':b,'pc_candidates':sorted(v),'ambiguous':len(v)!=1}
                             for (a,b),v in sorted(class_layouts.items())],
            'records':records,'generic_pc_vertex_serialization_verified':False,'runtime_verified':False,'installation_approved':False}


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for key in KEYS:parser.add_argument('--'+key.replace('_','-'),type=Path,required=True)
    parser.add_argument('--out',type=Path,required=True);a=parser.parse_args();out=a.out.resolve()
    root=Path(__file__).resolve().parents[2]
    need(not out.exists() and out!=root and root not in out.parents,'private new output required')
    report=audit(vars(a));out.parent.mkdir(parents=True,exist_ok=True)
    with out.open('x',encoding='utf-8') as f:json.dump(report,f,separators=(',',':'));f.write('\n')
    print(json.dumps(report['counts'],indent=2))
