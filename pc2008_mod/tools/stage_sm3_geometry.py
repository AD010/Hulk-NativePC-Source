#!/usr/bin/env python3
"""Decode authenticated USA EoR mesh windows to D3D9 float vertex/index data.

Source declarations and ordinal lanes are preserved. Sequential group parsing
is not proof of live surface ownership or a complete model serializer. Private output only.
Requires numpy on the offline converter host, never on the game PC.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import struct
import tempfile

import numpy as np
import audit_pc_world_witnesses as evidence
from audit_model_material_layout import surfaces as material_surfaces, material_candidate
from model_mesh_groups import read as read_mesh_groups, extended_half_lanes, EXPECTED_EXTENDED

INDEX_SHA='ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
ARC_SHA='dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c'
# First explicit float3 position declaration; the preceding five bytes vary
# across the original mesh groups. Require independent extent and ordinal checks.
MARKER=re.compile(b'[\x02-\x10][\x0c-\xc0]\x00\x02\x00\x00\x0c')
ATTR={(0x10,3,0):'snorm8',(0x10,6,0):'snorm8',(0x10,10,0):'argb8',
      (0x10,1,0):'unorm8',(0x11,2,0):'uint8'}


def need(ok,msg):
    if not ok:raise ValueError(msg)


def sha(b):return hashlib.sha256(b).hexdigest()


def xenos_half_to_float(bits):
    """Expand Xbox 360 vertex FLOAT16, not IEEE binary16.

    Exponent 31 is finite on Xenos (65536 through 131008). See Xenia
    dxbc_shader_translator_fetch.cc and DirectXMath 3.03 known issues:
    https://walbourn.github.io/known-issues-directxmath-3-03/
    Do not apply this to unrelated PC or texture formats.
    """
    need(bits.dtype.kind=='u' and bits.dtype.itemsize==2,'Xbox HALF bit lanes')
    b=bits.astype(np.uint32);exponent=(b>>10)&31;fraction=b&1023
    significand=(fraction+np.where(exponent==0,0,1024)).astype(np.float32)
    power=np.maximum(exponent.astype(np.int32),1)-25
    value=np.ldexp(significand,power).astype('<f4')
    # Apply the sign as bits to preserve negative zero as well as negatives.
    return (value.view('<u4') | ((b&0x8000)<<16)).astype('<u4').view('<f4')


def decode(raw,at):
    need(0<=at and at+15<=len(raw),'header extent')
    attrs,stride,zero=raw[at+5:at+8]
    need(2<=attrs<=16 and 12<=stride<=192 and stride%4==0 and zero==0,'mesh header')
    end=at+8+attrs*4
    need(end+7<=len(raw),'counts extent')
    decl=raw[at+8:end];rows=[tuple(decl[i:i+4]) for i in range(0,len(decl),4)]
    need(rows[0]==(2,0,0,12),'position declaration')
    ni=int.from_bytes(raw[end:end+3],'big');nv=struct.unpack_from('>I',raw,end+3)[0]
    ib=end+7;vb=ib+2*ni;finish=vb+nv*stride
    need(3<=ni<=65535 and ni%3==0 and 3<=nv<=65535 and nv//2<=ni<=64*nv and finish<=len(raw),'mesh extent')
    indices=np.frombuffer(raw,dtype='>u2',count=ni,offset=ib)
    need(int(indices.max())==nv-1,'index bounds')
    def lanes(dtype,components,offset):
        t=np.dtype(dtype)
        need(offset+components*t.itemsize<=stride,'attribute extent')
        return np.ndarray((nv,components),dtype=t,buffer=raw,offset=vb+offset,strides=(stride,t.itemsize))
    # Positions and attributes are converted in their source declaration order.
    # The last scalar is NOT padding. Its original bit values form a 16384
    # vertex ordinal ring. Do not assign it a shader semantic automatically.
    positions=lanes('>f4',3,0)
    need(np.isfinite(positions).all() and np.abs(positions).max()<=1e6,'positions')
    values=[positions.astype('<f4')];offset=12;seen={(0,0)}
    for t,u,j,e in rows[1:-1]:
        kind=ATTR.get((t,u,j),'half4' if t==0x2e and u==5 and j<8 else None)
        width=8 if kind=='half4' else 4
        need(kind and (u,j) not in seen and e==offset+width and e<=stride,'source declaration')
        if kind=='half4':v=xenos_half_to_float(lanes('>u2',4,offset))
        elif kind=='snorm8':v=np.maximum(lanes('i1',4,offset).astype('<f4')/np.float32(127),np.float32(-1))
        elif kind=='argb8':v=lanes('u1',4,offset)[:,[1,2,3,0]].astype('<f4')/np.float32(255)
        elif kind=='unorm8':v=lanes('u1',4,offset).astype('<f4')/np.float32(255)
        else:v=lanes('u1',4,offset).astype('<f4')
        need(np.isfinite(v).all(),'nonfinite attribute')
        values.append(v);seen.add((u,j));offset=e
    t,u,j,e=rows[-1]
    need(t==0 and u==5 and e==0 and (u,j) not in seen and offset+4==stride,'ordinal declaration')
    ordinal=lanes('>f4',1,offset)
    need(np.array_equal(ordinal[:,0],np.arange(nv,dtype=np.uint32)%16384),'ordinal witness')
    values.append(ordinal.astype('<f4'))
    vertices=np.concatenate(values,axis=1,dtype='<f4')
    native_stride=vertices.shape[1]*4
    need(native_stride==12+16*(attrs-2)+4 and vertices.shape[0]==nv,'native layout')
    return finish,decl,nv,ni,native_stride,vertices.tobytes(),indices.astype('<u2').tobytes()


def windows(raw,start=0):
    finish=start
    for m in MARKER.finditer(raw,start+5):
        at=m.start()-5
        if at<finish:continue
        try:result=decode(raw,at)
        except (ValueError,struct.error):continue
        finish=result[0]
        yield at,result


def prepare(index,arc,out,*,effects=None,xex=None,image=None):
    index,arc,out=map(lambda p:Path(p).resolve(),(index,arc,out))
    idx=index.read_bytes();source=arc.read_bytes()
    need(sha(idx)==INDEX_SHA and sha(source)==ARC_SHA,'wrong original USA model generation')
    groups=evidence.groups(idx,'>');entries=groups['Models'];evidence.checked_arc(source,entries)
    need(len(entries)==4174,'model count')
    registrations=None;registration_report=None
    supplied=(effects is not None,xex is not None,image is not None)
    need(not any(supplied) or all(supplied),'provide original effects, XEX and expanded image together')
    if all(supplied):
        from audit_xbox_shader_registrations import audit as audit_registrations
        registration_report=audit_registrations({'xb_index':index,'xb_models':arc,
            'xb_effects':effects,'xb_xex':xex,'xb_image':image})
        registrations={r['class_crc32']:r for r in registration_report['records']}
        need(len(registrations)==77,'complete source shader registration required')
    root=Path(__file__).resolve().parents[2]
    need(not out.exists() and (root==Path('/') or (out!=root and root not in out.parents)),'private new output required')
    out.parent.mkdir(parents=True,exist_ok=True)
    stats=Counter();records=[];models=[];layouts=Counter();digest=hashlib.sha256();owners=set();extended=[]
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';stage.mkdir()
        with (stage/'geometry.bin').open('xb') as f:
            for key,(off,size,reserved) in sorted(entries.items()):
                raw=source[off:off+size]
                name,material_end,materials=material_surfaces(raw,key,'>',groups['Textures'])
                surfaces=len(materials)
                first=len(records);source_sha=sha(raw)
                group_end,groups_in_model=read_mesh_groups(raw,material_end,'>',surfaces)
                stats['mesh_groups']+=len(groups_in_model)
                stats['empty_mesh_groups']+=sum(not group['meshes'] for group in groups_in_model)
                for group in groups_in_model:
                    for mesh in group['meshes']:
                        at=mesh['source_offset'];stats['declared_meshes']+=1
                        finish,decl,nv,ni,stride,v,i=decode(raw,at)
                        counts=extended_half_lanes(raw,mesh)
                        if counts:
                            extended.append({'model':key,'source_offset':at,'components':counts})
                        need((finish,decl,nv,ni)==(mesh['vertex_end'],bytes.fromhex(mesh['declaration']),
                                                   mesh['vertices'],mesh['indices']),'declared mesh decoder extent mismatch')
                        material=material_candidate(raw,at,material_end,materials)
                        owners.add((key,material['ordinal']))
                        stats['material_index_candidates']+=1
                        # Per-window header followed by original compact declaration,
                        # interleaved native FLOAT3/FLOAT4/ordinal and LE UINT16 indices.
                        header=b'HSM3GEO1'+bytes.fromhex(source_sha)+struct.pack('<6I',key,at,nv,ni,stride,len(decl)//4)
                        payload=header+decl+v+i;position=f.tell();f.write(payload);digest.update(payload)
                        records.append({'model':key,'source_offset':at,'offset':position,'bytes':len(payload),
                            'sha256':sha(payload),'vertices':nv,'indices':ni,'stride':stride,'declaration':decl.hex(),
                            'source_material_index':material['ordinal'],'source_material_class_crc32':material['class_crc32'],
                            'source_material_texture_ids':material['texture_ids'],
                            'source_material_header_offset':material['header_offset'],
                            'source_group_index':group['group_index'],'source_group_id':group['group_id'],
                            'source_mesh_index':mesh['mesh_index'],'source_bone_palette':mesh['bone_palette']})
                        if registrations is not None:
                            binding=registrations[material['class_crc32']]
                            records[-1].update(source_effect_id=binding['effect_id'],
                                source_effect_name=binding['effect'],source_shader_class=binding['class'],
                                source_shader_constructor_va=binding['call_va'])
                            stats['source_effect_bound_meshes']+=1
                        stats['meshes']+=1;stats['vertices']+=nv;stats['indices']+=ni;layouts[decl.hex()]+=1
                count=len(records)-first
                models.append({'id':key,'name':name,'source_sha256':source_sha,'surfaces':surfaces,
                               'material_end':material_end,'mesh_groups_end':group_end,'groups':groups_in_model,
                               'first':first,'count':count})
                stats['models']+=1;stats['models_with_windows']+=bool(count)
                stats['zero_surface_without_windows']+=not count and not surfaces
        # The original corpus counts are pinned; this does not assert that
        # every material surface has exactly one mesh or that all are decoded.
        need(stats['meshes']==17143 and stats['models_with_windows']==3806 and
             stats['vertices']==2523469 and stats['indices']==5816121 and len(layouts)==21,'decoded corpus drift')
        need(stats['declared_meshes']==17143 and stats['mesh_groups']==11265 and stats['empty_mesh_groups']==450 and
             {(r['model'],r['source_offset']):r['components'] for r in extended}==EXPECTED_EXTENDED,
             'declared mesh corpus drift')
        stats['rejected_meshes']=0
        stats['extended_half_meshes']=len(extended)
        stats['extended_half_components']=sum(sum(r['components']) for r in extended)
        stats['distinct_material_candidates']=len(owners)
        need(stats['material_index_candidates']==17143 and len(owners)==9394,
             'source material index coverage drift')
        report={'format':'HulkPC-native-geometry-candidate-v1','source_index_sha256':INDEX_SHA,
            'source_archive_sha256':ARC_SHA,'bank_sha256':digest.hexdigest(),'counts':dict(stats),
            'layouts':dict(layouts),'models':models,'meshes':records,'rejected_meshes':[],'extended_half_meshes':extended,
            'vertex_half_format':'xenos-extended-float16',
            'sequential_mesh_group_ownership_verified':True,'surface_ownership_verified':False,
            'source_material_index_bounds_verified':True,
            'complete_model_serialization_verified':False,'runtime_verified':False,'installation_approved':False}
        if registration_report is not None:
            need(stats['source_effect_bound_meshes']==stats['meshes'],'unbound source shader mesh')
            report['source_shader_registration_verified']=True
            report['source_shader_registration_pins']=registration_report['source_pins']
        else:
            report['source_shader_registration_verified']=False
        (stage/'catalog.json').write_text(json.dumps(report,separators=(',',':'))+'\n',encoding='utf-8')
        stage.rename(out)
    return {k:v for k,v in report.items() if k not in ('models','meshes','layouts')}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('index','arc','out'):p.add_argument('--'+n,type=Path,required=True)
    for n in ('effects','xex','image'):p.add_argument('--'+n,type=Path)
    a=p.parse_args();print(json.dumps(prepare(a.index,a.arc,a.out,effects=a.effects,xex=a.xex,image=a.image),indent=2))
