#!/usr/bin/env python3
"""Typed variable key array in otherwise simple retail model footers.

The keys are opaque u32 values, not assumed to be resource IDs. Only the
zero-count trailing object and the existing simple footer family qualify.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct

import audit_pc_world_witnesses as evidence
from audit_model_material_layout import PINS, need, surfaces
from model_mesh_groups import read
from model_footer_codec import inspect as inspect_simple, convert as convert_simple, SIZE

KEYS=('pc_index','pc_models','xb_index','xb_models')


def split(raw,order):
    need(order in ('<','>') and len(raw)>=SIZE,'keyed model footer extent')
    count,=struct.unpack_from(order+'I',raw,64)
    need(0<count<=1024 and len(raw)==SIZE+4*count,'keyed model footer count/extent')
    values=struct.unpack_from(order+f'{count}I',raw,68)
    base=raw[:64]+bytes(4)+raw[68+4*count:]
    fields=inspect_simple(base,order)
    return base,values,fields


def convert(raw,source,target):
    base,values,fields=split(raw,source)
    other=convert_simple(base,source,target)
    result=other[:64]+struct.pack(target+f'{1+len(values)}I',len(values),*values)+other[68:]
    need(split(result,target)==(other,values,fields),'keyed model footer roundtrip')
    return result


def sha(data):return hashlib.sha256(data).hexdigest()


def audit(paths):
    raw={k:Path(paths[k]).read_bytes() for k in KEYS}
    need(all(sha(raw[k])==PINS[k] for k in KEYS),'original model generation identity')
    counts={};records={};original_ids={};key_sets={}
    for label,order,target in (('pc','<','>'),('xb','>','<')):
        index=evidence.groups(raw[label+'_index'],order);arc=raw[label+'_models'];ids=index['Models'];original_ids[label]=set(ids)
        evidence.checked_arc(arc,ids);stats=Counter();rows={};keys=set()
        for key in sorted(ids):
            source=evidence.record(arc,ids,key);name,at,materials=surfaces(source,key,order,index['Textures'])
            end,_=read(source,at,order,len(materials));tail=source[end:]
            if len(tail)<=SIZE:continue
            count,=struct.unpack_from(order+'I',tail,64)
            if not 0<count<=1024 or len(tail)!=SIZE+4*count:continue
            _,values,fields=split(tail,order);native=convert(tail,order,target)
            need(convert(native,target,order)==tail,'original keyed footer roundtrip')
            stats['footers']+=1;stats['keys']+=len(values);keys.update(values)
            rows[key]={'id':key,'name':name,'source_offset':end,'source_sha256':sha(tail),
                       'converted_sha256':sha(native),'opaque_keys':values,**fields}
        stats['unique_keys']=len(keys);counts[label]=dict(stats);records[label]=rows;key_sets[label]=keys
    need(counts=={'pc':{'footers':31,'keys':145,'unique_keys':122},
                  'xb':{'footers':167,'keys':1054,'unique_keys':668}},'keyed footer corpus drift')
    need(len(records['xb'].keys()-original_ids['pc'])==152,'Xbox-only keyed footer census')
    shared=records['pc'].keys()&records['xb'].keys()
    comparisons={'shared':len(shared),'full_byte_equal':sum(records['pc'][k]['source_sha256']==records['xb'][k]['converted_sha256'] for k in shared),
                 'opaque_keys_equal':sum(records['pc'][k]['opaque_keys']==records['xb'][k]['opaque_keys'] for k in shared)}
    return {'format':'HulkPC-keyed-model-footer-v1','source_pins':{k:PINS[k] for k in KEYS},'counts':counts,'shared':comparisons,
            'xbox_only':152,'key_semantics_verified':False,'complete_model_serialization_verified':False,
            'runtime_verified':False,'installation_approved':False,'records':{k:list(v.values()) for k,v in records.items()}}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in KEYS:p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    p.add_argument('--out',type=Path,required=True);a=p.parse_args();out=a.out.resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and out!=root and root not in out.parents,'private new output required')
    report=audit(vars(a));out.parent.mkdir(parents=True,exist_ok=True)
    with out.open('x',encoding='utf-8') as f:json.dump(report,f,separators=(',',':'));f.write('\n')
    print(json.dumps({k:v for k,v in report.items() if k not in ('records','source_pins')},indent=2))
