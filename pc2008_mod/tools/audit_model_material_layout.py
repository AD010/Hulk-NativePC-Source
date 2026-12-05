#!/usr/bin/env python3
"""Sequential original EoR model material reader (PC and USA Xbox 360).

Material class hashes are case-sensitive CRC32, not ShaderEffect resource IDs.
Xbox class->effect name matches are source candidates, never live pass proof.
No resource conversion, runtime activation, or game file modification.
"""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
import mmap
from pathlib import Path
import re
import struct
import zlib
from contextlib import ExitStack
import audit_pc_world_witnesses as evidence
from pc_material_wire import decode as decode_pc_material

PINS={
 'pc_index':'3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a',
 'pc_models':'7823900ab4c24a0155726bd28137f6137f227edc212bac8bdbc75d2887a7a94d',
 'pc_exe':'6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233',
 'xb_index':'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
 'xb_models':'dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c',
 'xb_effects':'c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd',
}
NAME=re.compile(rb'[A-Za-z0-9_][A-Za-z0-9_. -]*')
CLASS=re.compile(rb'ELastGen[A-Za-z0-9_]+Shader\x00')


def need(ok,message):
    if not ok:raise ValueError(message)


def sha(raw):return hashlib.sha256(raw).hexdigest()


def name_at(raw,at,limit):
    end=raw.find(b'\0',at,min(len(raw),at+limit+1))
    need(end>at and NAME.fullmatch(raw[at:end]),'material name extent or alphabet')
    return raw[at:end],end+1


def surfaces(raw,key,endian,textures):
    need(endian in ('<','>') and 16<=len(raw)<=32<<20,'model extent/order')
    need(raw[:6]==(b'\x01\0\0\0\0\0' if endian=='<' else b'\0\x01\0\0\0\0'),'model header')
    name,at=name_at(raw,6,128)
    need(zlib.crc32(name.upper())==key or (key==0x21e3a96c and name==b'hulk_front-end_model'),'model identity')
    need(at+5<=len(raw) and raw[at] in (0,3),'model kind')
    count,=struct.unpack_from(endian+'I',raw,at+1);at+=5
    need(count<=1024,'surface count')
    result=[]
    for ordinal in range(count):
        start=at;material,at=name_at(raw,at,256)
        need(at+44<=len(raw),'surface header extent')
        words=struct.unpack_from(endian+'11I',raw,at)
        extent=words[8];class_id=words[10];block=at+44;stop=block+extent
        need(words[5]==1 and (words[2]==7 or words[2]>=0xfffffff0) and class_id and stop<=len(raw),'surface descriptor')
        if endian=='>':
            need(extent>=12 and extent%4==0,'Xbox material block extent')
            a,b,nt=struct.unpack_from('>III',raw,block)
            need(nt<=7 and 12+4*nt<=extent,'Xbox texture count')
            first=block+12
            header=[a,b]
        else:
            need(extent>=57,'PC material block extent')
            nt,=struct.unpack_from('<I',raw,block)
            need(nt<=2 and extent==57+4*nt,'PC texture count/extent')
            first=block+4
            header=[]
        ids=struct.unpack_from(endian+str(nt)+'I',raw,first)
        need(all(k in textures and k and textures[k][1]>0 and not textures[k][2] for k in ids),'unindexed texture owner')
        if endian=='<':
            native=decode_pc_material(raw[at+40:stop],words[9],
                lambda k:k in textures and textures[k][1]>0 and not textures[k][2])
            need(native.textures==ids,'PC counted texture order')
        # Keep legacy report fields stable for previously pinned candidates.
        # Keep unknown scalar tail opaque. Do not interpret these values as
        # register assignments, sampler order, or a complete PC material ABI.
        tail=first+4*nt
        result.append({'ordinal':ordinal,'name':material.decode('ascii'),'name_offset':start,
            'header_offset':at,'block_offset':block,'end':stop,'class_crc32':class_id,
            'material_key':words[9],'flags':words[2],'block_header':header,
            'texture_ids':list(ids),'texture_offsets':[first+4*i for i in range(nt)],
            'tail_offset':tail,'tail_bytes':stop-tail,'tail_sha256':sha(raw[tail:stop])})
        at=stop
    return name.decode('ascii'),at,result


def material_candidate(raw,at,material_end,materials):
    # Authenticated source field preceding the vertex declaration, not an
    # inferred mesh ordinal. The runtime interpretation remains unverified.
    need(material_end<=at and at+5<=len(raw),'mesh material field extent')
    ordinal,=struct.unpack_from('>I',raw,at+1)
    need(ordinal<len(materials) and materials[ordinal]['ordinal']==ordinal,
         'mesh material index outside source table')
    return materials[ordinal]


def pc_classes(exe):
    names=defaultdict(set)
    for m in CLASS.finditer(exe):
        name=m[0][:-1];names[zlib.crc32(name)].add(name.decode('ascii'))
    return names


def xbox_effect_candidates(arc,entries):
    candidates=defaultdict(set)
    for key in entries:
        raw=evidence.record(arc,entries,key);name,_=name_at(raw,0,128)
        need(zlib.crc32(name.upper())==key,'effect identity')
        for suffix in (b'Shader',b''):
            candidate=b'E'+name+suffix
            candidates[zlib.crc32(candidate)].add((key,name.decode('ascii'),candidate.decode('ascii')))
    return candidates


def census(arc,groups,endian,names):
    evidence.checked_arc(arc,groups['Models'])
    stats=Counter();classes=Counter();unique=set();models=[]
    for key in groups['Models']:
        raw=evidence.record(arc,groups['Models'],key)
        name,end,rows=surfaces(raw,key,endian,groups['Textures'])
        stats['models']+=1;stats['surfaces']+=len(rows)
        for row in rows:
            c=row['class_crc32'];classes[c]+=1
            unique.update(row['texture_ids']);stats['texture_references']+=len(row['texture_ids'])
            stats['matched_surfaces']+=len(names.get(c,()))==1
        models.append({'id':key,'name':name,'source_sha256':sha(raw),'material_end':end,'surfaces':rows})
    stats['classes']=len(classes);stats['unique_textures']=len(unique)
    stats['matched_classes']=sum(len(names.get(c,()))==1 for c in classes)
    return {'counts':dict(stats),'classes':[{'crc32':c,'surfaces':n,'matches':sorted(names.get(c,()))}
            for c,n in sorted(classes.items())],'models':models}


def build(paths):
    with ExitStack() as stack:
        raw={}
        for key,pin in PINS.items():
            f=stack.enter_context(Path(paths[key]).open('rb'))
            if key.endswith('index') or key=='pc_exe':data=f.read()
            else:data=stack.enter_context(mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ))
            need(sha(data)==pin,'original source digest: '+key);raw[key]=data
        p=evidence.groups(raw['pc_index'],'<');x=evidence.groups(raw['xb_index'],'>')
        evidence.checked_arc(raw['xb_effects'],x['ShaderEffects'])
        pc=census(raw['pc_models'],p,'<',pc_classes(raw['pc_exe']))
        xb=census(raw['xb_models'],x,'>',xbox_effect_candidates(raw['xb_effects'],x['ShaderEffects']))
    need(pc['counts']=={'models':1823,'surfaces':3762,'texture_references':3171,'matched_surfaces':3762,
        'classes':24,'unique_textures':1095,'matched_classes':24},'PC material census drift')
    need(xb['counts']=={'models':4174,'surfaces':11622,'texture_references':42357,'matched_surfaces':11597,
        'classes':77,'unique_textures':5996,'matched_classes':75},'Xbox material census drift')
    return {'format':'HulkPC-sequential-model-material-layout-v1','source_pins':PINS,
        'pc':pc,'xbox':xb,'live_shader_class_registration_verified':False,
        'mesh_surface_ownership_verified':False,'runtime_verified':False,'installation_approved':False}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in PINS:p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    p.add_argument('--out',type=Path,required=True);a=p.parse_args();out=a.out.resolve()
    root=Path(__file__).resolve().parents[2]
    need(not out.exists() and out!=root and root not in out.parents,'private new output required')
    report=build(vars(a));out.parent.mkdir(parents=True,exist_ok=True)
    with out.open('x',encoding='utf-8') as f:json.dump(report,f,separators=(',',':'))
    print(json.dumps({k:report[k]['counts'] for k in ('pc','xbox')},indent=2))
