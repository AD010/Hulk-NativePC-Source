#!/usr/bin/env python3
"""Exact 116-byte retail model footer family, with reversible endian conversion.

The trailing 0x5abad902/version/count/count record has a native writer at
HULK.EXE VA 0x5e68f7. Only the zero-count variant is handled here. Nonempty
object graphs and the semantics of unknown fields are deliberately excluded.
"""
import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import struct

import audit_pc_world_witnesses as evidence
from audit_model_material_layout import surfaces, PINS, need
from model_mesh_groups import read

KEYS=('pc_index','pc_models','pc_exe','xb_index','xb_models')
SIZE=116


def sha(raw):return hashlib.sha256(raw).hexdigest()


def inspect(raw,order):
    need(order in ('<','>') and len(raw)==SIZE,'simple model footer extent')
    bounds=struct.unpack_from(order+'12f',raw)
    need(raw[:24]==raw[24:48] and all(map(math.isfinite,bounds)) and
         all(a<=b for a,b in zip(bounds[:3],bounds[3:6])),'model footer duplicate bounds')
    flags=tuple(raw[48:50]);lane,=struct.unpack_from(order+'H',raw,76)
    need(all(f in (0,1) for f in flags) and (lane==65535 if flags[0]==0 else lane<=123),
         'model footer flags/index lane')
    need(raw[50:76]==bytes(26) and raw[78:86]==bytes(8) and raw[94:100]==b'\0\x01\0\0\0\0',
         'simple model footer fixed fields')
    scalars=struct.unpack_from(order+'2f',raw,86)
    need(all(map(math.isfinite,scalars)),'model footer scalar fields')
    need(struct.unpack_from(order+'4I',raw,100)==(0x5abad902,1,0,0),'nonempty or unknown trailing model object')
    return {'bounds':bounds[:6],'flags':flags,'index_lane':lane,'scalars':scalars}


def convert(raw,source,target):
    fields=inspect(raw,source);need(target in ('<','>'),'target order')
    if source==target:return raw
    # Reverse only the typed scalar lanes. Byte flags and all zero regions
    # are carried unchanged; preserve float bit patterns, including -0.0.
    out=bytearray(raw)
    for at,size in [(i,4) for i in range(0,48,4)]+[(76,2),(86,4),(90,4)]+[(i,4) for i in range(100,116,4)]:
        out[at:at+size]=raw[at:at+size][::-1]
    result=bytes(out);need(inspect(result,target)==fields,'simple footer field roundtrip')
    return result


def audit(paths):
    raw={k:Path(paths[k]).read_bytes() for k in KEYS}
    need(all(sha(raw[k])==PINS[k] for k in KEYS),'original model/exe generation identity')
    # push signature; push stream; store sum; call the native u32 writer.
    # Exact image hash pins the disassembly witness as well as the corpus.
    need(raw['pc_exe'][0x1e5b06:0x1e5b0b]==b'\x68\x02\xd9\xba\x5a','native trailer writer identity')
    candidates={};counts={};all_ids={};rows=[]
    for label,order,target in (('pc','<','>'),('xb','>','<')):
        index=evidence.groups(raw[label+'_index'],order);arc=raw[label+'_models'];ids=index['Models'];all_ids[label]=set(ids)
        evidence.checked_arc(arc,ids);selected={};stats=Counter()
        for key in sorted(ids):
            source=evidence.record(arc,ids,key);name,at,materials=surfaces(source,key,order,index['Textures'])
            end,groups=read(source,at,order,len(materials));tail=source[end:];stats['models']+=1
            if len(tail)!=SIZE:continue
            field=inspect(tail,order);native=convert(tail,order,target)
            need(convert(native,target,order)==tail,'simple footer byte roundtrip')
            selected[key]=(name,tail,native);stats['simple_footers']+=1
            stats['without_meshes']+=not any(group['meshes'] for group in groups)
            stats['nonzero_scalar_fields']+=any(field['scalars'])
            rows.append({'platform':label,'id':key,'name':name,'source_offset':end,'source_sha256':sha(tail),'converted_sha256':sha(native),**field})
        candidates[label]=selected;counts[label]=dict(stats)
    p,x=candidates['pc'],candidates['xb'];shared=p.keys()&x.keys();comparison=Counter();differences=[]
    for key in sorted(shared):
        name,pc,_=p[key];_,_,native=x[key];comparison['shared']+=1
        comparison['full_byte_equal']+=pc==native
        comparison['non_bounds_byte_equal']+=pc[48:]==native[48:]
        if pc[48:]!=native[48:]:differences.append({'id':key,'name':name})
    need(counts['pc']=={'models':1823,'simple_footers':863,'without_meshes':255,'nonzero_scalar_fields':2} and
         counts['xb']=={'models':4174,'simple_footers':1082,'without_meshes':335,'nonzero_scalar_fields':1} and
         comparison=={'shared':620,'full_byte_equal':444,'non_bounds_byte_equal':616},'simple footer corpus drift')
    return {'format':'HulkPC-simple-model-footer-v1','source_pins':{k:PINS[k] for k in KEYS},'counts':counts,
            'shared_comparison':dict(comparison),'different_authored_non_bounds_fields':differences,
            'xbox_only_simple_footers':len(x.keys()-all_ids['pc']),'records':rows,
            'complete_model_serialization_verified':False,'runtime_verified':False,'installation_approved':False}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in KEYS:p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    p.add_argument('--out',type=Path,required=True);a=p.parse_args();out=a.out.resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and out!=root and root not in out.parents,'private new output required')
    report=audit(vars(a));out.parent.mkdir(parents=True,exist_ok=True)
    with out.open('x',encoding='utf-8') as f:json.dump(report,f,separators=(',',':'));f.write('\n')
    print(json.dumps({k:v for k,v in report.items() if k not in ('records','source_pins')},indent=2))
