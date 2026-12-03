#!/usr/bin/env python3
"""Encode verified binding recipes for the native C++ pass executor.

No material values, geometry or render-state guesses are serialized.
The compact table is a private candidate; not installed by this tool.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import zipfile

PIN='c23e1f9120c5a8021156575c5961d8114f312de9bade12a1a791c2b47af03f07'
KINDS={'logical_float_bank':1,'vertex_float_bank_texture':2,
       'texture_dimensions':6,'literal_f32_bits':7,'alpha_threshold':8}
FLAGS={'HulkSharedConstants_g_Booleans':3,'HulkSharedConstants_g_SwappedTexcoords':4,
       'HulkSharedConstants_g_SpecFlags':5}
HALF={'HulkSharedConstants_g_HalfPixelOffset':9,'gl_HalfPixel':10}
TEX={'1D':11,'2D':12,'Cube':13}


def need(ok,msg):
    if not ok:raise ValueError(msg)


def encode_op(op,stage):
    kind=op['kind'];reg=op['register'];count=op['count'];src=0
    if kind=='logical_flag':
        code=FLAGS[op['source']];src=op['bit'];need(0<=src<32,'flag extent')
    elif kind=='half_pixel':
        code=HALF[op['source']]
    elif kind=='material_texture':
        code=TEX[op['texture_kind']];src=op['source_slot']
        need(op['device_sampler']==reg+(257 if stage==1 else 0),'native sampler identity')
    else:
        code=KINDS[kind]
        if code==1:
            src=op['source_first']
            need(op['stage']==stage and op['source_count']==count and 0<=src<256 and 0<count<=256-src,'logical bank extent')
        elif code==2:
            need(stage==1 and reg==3 and op['source_count']==256 and op['device_sampler']==260,'vertex texture identity')
        elif code==6:
            src=op['source_slot'];need(op['mip']==0,'texture mip')
        elif code==7:need(op['bits']==0x7f7fffff,'literal identity')
    texture=code==2 or code>=11
    limit=(4 if stage==1 else 16) if texture else (256 if stage==1 else 224)
    need(op['register_set']==(3 if texture else 2) and 0<=reg<limit and 0<count<=limit-reg
         and (code==1 or count==1),'physical register extent')
    if code==6 or code>=11:need(0<=src<(4 if stage==1 else 16),'source sampler extent')
    return code,stage,reg,count,src


def encode(report):
    need(report['format']=='HulkPC-SM3-binding-recipes-v1' and not report['unresolved'] and
         report['program_count']==7791 and report['pass_count']==2597,'recipe generation')
    programs=report['programs'];passes=report['passes']
    need(len(programs)==7791 and len(passes)==2597,'recipe coverage')
    records=[];ops=[];indices={};counts=Counter()
    for name,r in sorted(programs.items()):
        stage=r['stage'];variant=r['variant']
        need(stage in (1,2) and (variant is None if stage==1 else variant in ('alpha0','alpha1')),'program stage')
        expected=r['source']+('.'+variant if variant else '')+('.vs_3_0.bin' if stage==1 else '.ps_3_0.bin')
        need(name==expected and not r['unresolved'],'program identity')
        src=bytes.fromhex(r['source']);digest=bytes.fromhex(r['bytecode_sha256'])
        need(len(src)==len(digest)==32,'digest extent')
        start=len(ops);used=set()
        for op in r['operations']:
            row=encode_op(op,stage);k,_,reg,n,_=row
            slots={(k==2 or k>=11,i) for i in range(reg,reg+n)}
            need(not slots&used,'overlapping operation');used|=slots
            ops.append(row);counts[k]+=1
        indices[name]=len(records)
        records.append(src+digest+struct.pack('<4I',stage,0 if variant is None else 1 if variant=='alpha0' else 2,start,len(ops)-start))
    rows=[];used=set();keys=set()
    for p in passes:
        key=(p['effect'],p['ordinal'])
        need(key not in keys,'duplicate pass');keys.add(key)
        names=[p[x] for x in ('vs','alpha0','alpha1')]
        need(all(n in indices and n not in used for n in names) and
             [(programs[n]['stage'],programs[n]['variant']) for n in names]==[(1,None),(2,'alpha0'),(2,'alpha1')] and
             programs[names[1]]['source']==programs[names[2]]['source'],'pass ownership')
        used.update(names);rows.append(struct.pack('<5I',*key,*(indices[n] for n in names)))
    need(len(used)==7791 and dict(counts) and len(ops)==sum(report['classified_operations'].values()),'operation coverage')
    result=b'HSM3ABI1'+struct.pack('<4I',1,len(records),len(rows),len(ops))+b''.join(records)+b''.join(rows)+b''.join(struct.pack('<5I',*op) for op in ops)
    return result,dict(counts)


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--recipes',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args()
    with a.recipes.open('rb') as f:need(hashlib.file_digest(f,'sha256').hexdigest()==PIN,'wrong recipe archive')
    with zipfile.ZipFile(a.recipes) as z:
        need(z.namelist()==['recipes.json'] and z.getinfo('recipes.json').file_size<=96<<20,'recipe archive layout')
        data,counts=encode(json.loads(z.read('recipes.json')))
    out=a.out.resolve();repo=Path(__file__).resolve().parents[3]
    need(not out.exists() and out!=repo and repo not in out.parents,'private new output required')
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        path=Path(tmp)/'abi.bin';path.write_bytes(data);path.rename(out)
    print(json.dumps({'bytes':len(data),'sha256':hashlib.sha256(data).hexdigest(),'operations':counts,
                      'programs':7791,'passes':2597,'runtime_verified':False}))


if __name__=='__main__':main()
