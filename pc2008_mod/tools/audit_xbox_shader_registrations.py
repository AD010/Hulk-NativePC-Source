#!/usr/bin/env python3
"""Recover class->effect bindings from original USA PowerPC constructors.

Input image is the expanded PE of the pinned original XEX (not the generated
host executable). Xenia/ReXGlue basic-image extraction is an offline tool
only. The mapping is source constructor evidence, not live SM3 pass proof.
"""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import re
import struct
import tempfile
import zlib

from audit_model_material_layout import PINS, need, sha, surfaces, evidence, xbox_effect_candidates

XEX='346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0'
IMAGE='aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29'
BASE=0x82000000
# XEX basic-image extraction returns a mapped image, not a disk-layout PE.
CONSTRUCTOR=0x82642210
GENERIC_VTABLE=0x8206b550
GENERIC_METHODS=(0x82643570,0x82643368,0x826431b0,0x82643270,0x826432f0,
                 0x82642410,0x82642460,0x82642d30,0x826422b8,0x82642310,
                 0x825dcd50,0x82642370,0x82642200,0x82642208)
CONSTRUCTOR_PREFIX=bytes.fromhex('7d8802a6480f55d99421ff907cbd2b787cc533787ce63b787c7f1b784bffb7a53d6082073bc00000396bb5507fa4eb78387f002c9bdf0028917f00004808d345')
KEYS=('xb_index','xb_models','xb_effects','xb_xex','xb_image')
PATTERN=(0x3d600000,0x38e00000,0x38ab0000,0x3d600000,0x38c00000,0x388b0000)
NAME=re.compile(rb'[A-Za-z_][A-Za-z0-9_]*')


def signed16(v):
    return (v&65535)-65536 if v&32768 else v&65535


def address(high,low):
    return (((high&65535)<<16)+signed16(low))&0xffffffff


def decode_call(words,va):
    """Exact straight-line register loads, optionally preserving this in r31."""
    if len(words)<7 or words[-1]&0xfc000003!=0x48000001:return None
    delta=words[-1]&0x3fffffc
    if delta&0x2000000:delta-=1<<26
    if va+delta!=CONSTRUCTOR:return None
    end=-2 if words[-2]==0x7c7f1b78 else -1
    a=words[end-6:end]
    if len(a)!=6 or tuple(v&0xffff0000 for v in a)!=PATTERN:return None
    return address(a[3],a[5]),address(a[0],a[2]),a[4]&65535,a[1]&65535


def sections(image):
    need(image[:2]==b'MZ','expanded executable DOS header');pe,=struct.unpack_from('<I',image,60)
    need(image[pe:pe+4]==b'PE\0\0','expanded PE identity')
    machine,count,_,_,_,optional,_=struct.unpack_from('<HHIIIHH',image,pe+4)
    need(machine==0x1f2 and 0<count<=32 and optional>=96,'PowerPC PE header')
    at=pe+24+optional;result={}
    for i in range(count):
        name,virtual_size,rva,size,offset,*_=struct.unpack_from('<8s6I2HI',image,at+40*i)
        name=name.rstrip(b'\0');need(name not in result and offset+size<=len(image) and rva+virtual_size<=len(image),'PE section extent')
        result[name]=(rva,offset,size,virtual_size)
    return result


def constructors(image):
    sec=sections(image);rva,off,n,virtual=sec[b'.text'];rr,ro,rn,rv=sec[b'.rdata']
    need(rva==0x1b2000 and off==0x1a6600,'USA PowerPC text generation')
    need(image[CONSTRUCTOR-BASE:CONSTRUCTOR-BASE+len(CONSTRUCTOR_PREFIX)]==CONSTRUCTOR_PREFIX,'mapped constructor prologue')
    need(struct.unpack_from('>14I',image,GENERIC_VTABLE-BASE)==GENERIC_METHODS,'mapped constructor vtable')
    need(all(BASE+rva<=v<BASE+rva+virtual and v%4==0 for v in GENERIC_METHODS),'mapped virtual method extent')
    def string(va):
        pos=va-BASE
        need(rr<=pos<rr+rv,'constructor string outside rdata')
        z=image.find(b'\0',pos,min(pos+129,rr+rv));need(z>pos and NAME.fullmatch(image[pos:z]),'constructor string identity')
        return image[pos:z]
    code=memoryview(image)[rva:rva+(virtual&~3)];result=defaultdict(list);calls=0
    for i,(ins,) in enumerate(struct.iter_unpack('>I',code)):
        if ins&0xfc000003!=0x48000001:continue
        va=BASE+rva+i*4;d=ins&0x3fffffc
        if d&0x2000000:d-=1<<26
        if va+d!=CONSTRUCTOR:continue
        calls+=1
        if i<7:continue
        decoded=decode_call(struct.unpack_from('>8I',code,(i-7)*4),va)
        if decoded is None:continue
        c,e,flags,kind=decoded;cls,effect=string(c),string(e)
        result[zlib.crc32(cls)].append({'class':cls.decode('ascii'),'effect':effect.decode('ascii'),'call_va':va,'class_va':c,'effect_va':e,'flags':flags,'kind':kind})
    need(calls==201 and sum(map(len,result.values()))==192 and len(result)==192,'original constructor census')
    return result


def audit(paths):
    raw={k:Path(paths[k]).read_bytes() for k in KEYS};pins={**{k:PINS[k] for k in KEYS[:3]},'xb_xex':XEX,'xb_image':IMAGE}
    need(all(sha(raw[k])==pins[k] for k in KEYS),'original USA source identity')
    g=evidence.groups(raw['xb_index'],'>');ma=raw['xb_models'];ea=raw['xb_effects'];evidence.checked_arc(ma,g['Models']);evidence.checked_arc(ea,g['ShaderEffects'])
    source=constructors(raw['xb_image']);heuristic=xbox_effect_candidates(ea,g['ShaderEffects']);counts=Counter();rows=[]
    for k in g['Models']:
        _,_,m=surfaces(evidence.record(ma,g['Models'],k),k,'>',g['Textures']);counts.update(v['class_crc32'] for v in m)
    for cid,n in sorted(counts.items()):
        matches=source[cid];need(len(matches)==1,'unresolved or ambiguous shader constructor')
        m=matches[0];eid=zlib.crc32(m['effect'].upper().encode('ascii'))
        need(eid in g['ShaderEffects'] and evidence.record(ea,g['ShaderEffects'],eid).split(b'\0',1)[0]==m['effect'].encode('ascii'),'constructor effect not in original archive')
        old=heuristic.get(cid,set());rows.append({**m,'class_crc32':cid,'effect_id':eid,'surfaces':n,'old_name_candidate_matches':(eid,m['effect'],m['class']) in old})
    need(len(rows)==77 and sum(counts.values())==11622 and sum(v['old_name_candidate_matches'] for v in rows)==75,'original surface class census')
    return {'format':'HulkPC-USA-shader-constructor-bindings-v1','source_pins':pins,'address_space':'mapped_image_rva','constructor_va':CONSTRUCTOR,'generic_vtable_va':GENERIC_VTABLE,'generic_method_vas':GENERIC_METHODS,'constructor_calls':201,'typed_constructor_matches':192,'model_classes':len(rows),'model_surfaces':sum(counts.values()),'records':rows,'live_sm3_pass_verified':False,'runtime_verified':False,'installation_approved':False}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in KEYS:p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    p.add_argument('--out',type=Path,required=True);a=p.parse_args();out=a.out.resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=v and out not in v.parents and v not in out.parents for v in (root,*(getattr(a,k).resolve() for k in KEYS))),'private new output required')
    report=audit(vars(a));out.parent.mkdir(parents=True,exist_ok=True)
    with out.open('x',encoding='utf-8') as f:json.dump(report,f,indent=2);f.write('\n')
    print(json.dumps({k:v for k,v in report.items() if k not in ('records','source_pins')},indent=2))
