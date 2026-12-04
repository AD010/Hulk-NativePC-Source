#!/usr/bin/env python3
"""Reproduce a private native particle candidate from pinned retail inputs.

PC payloads and offsets are preserved. New material flags use the observed
PC mask; this is an offline candidate policy, not proven runtime equivalence.
"""
import argparse
from collections import Counter
import hashlib
import json
import mmap
from pathlib import Path
import struct
import tempfile
import zlib

import audit_pc_world_witnesses as evidence
from pc_dataset_codec import decode, need
from particle_codec import record, candidate

PINS = {
    'pc_index':'3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a',
    'pc_datasets':'c7bd0931931d9a7fa947607e59727624b00f6aadef5e09c45fe395a171771fd3',
    'xb_index':'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
    'xb_particles':'a62c8270a430d2a16aa5a078205ff1f118c207751ddff35c3e5772454ebeae31',
}


def sha(raw):
    return hashlib.sha256(raw).hexdigest()


def index_with_particles(raw, groups, rows):
    # Preserve all original group names, padding and unrelated index bytes.
    offsets=list(struct.unpack_from('<53I',raw,4))
    i=2*list(groups).index('PclEffects')+1
    keys=sorted(rows)
    table=struct.pack('<I',len(keys))+b''.join(struct.pack('<I',k) for k in keys)
    table+=b''.join(struct.pack('<III',*rows[k]) for k in keys)
    delta=len(table)-(offsets[i+1]-offsets[i])
    result=bytearray(raw[:offsets[i]]+table+raw[offsets[i+1]:])
    struct.pack_into('<53I',result,4,*(o+(delta if j>i else 0) for j,o in enumerate(offsets)))
    need(evidence.groups(result,'<')=={**groups,'PclEffects':rows},'particle index roundtrip')
    return bytes(result)


def footer(arc, rows, order, timestamp_size):
    evidence.checked_arc(arc,rows)
    end,=struct.unpack_from('<I',arc);n,=struct.unpack_from(order+'I',arc,end)
    need(n==len(rows),'particle footer count');at=end+4;prev=-1
    for _ in range(n):
        key,off,size=struct.unpack_from(order+'III',arc,at);at+=12
        stop=arc.find(b'\0',at,min(at+240,len(arc)))
        need(stop>at and stop+1+timestamp_size<=len(arc),'particle footer name extent')
        name=arc[at:stop];at=stop+1+timestamp_size
        need(key>prev and rows.get(key)==(off,size,0) and zlib.crc32(name.upper())==key,'particle footer identity');prev=key
    need(len(arc)%32==0 and len(arc)-at<32 and not any(arc[at:]),'particle footer padding')


def build(paths,out,*,witnessed_materials=False):
    paths={k:Path(v).resolve() for k,v in paths.items()};out=Path(out).resolve()
    root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,*paths.values())), 'private new output required')
    pi,xi,xa=(paths[k].read_bytes() for k in ('pc_index','xb_index','xb_particles'))
    need(tuple(map(sha,(pi,xi,xa)))==tuple(PINS[k] for k in ('pc_index','xb_index','xb_particles')),'original source identity')
    p=evidence.groups(pi,'<');x=evidence.groups(xi,'>');pr=p['PclEffects'];xr=x['PclEffects']
    footer(xa,xr,'>',12);pc={}
    with paths['pc_datasets'].open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as data:
        need(sha(data)==PINS['pc_datasets'],'original PC datasets identity')
        evidence.checked_arc(data,p['Datasets'])
        for k in p['Datasets']:
            _,groups=decode(evidence.record(data,p['Datasets'],k),'<',p,k)
            for _,g,rr in groups:
                if g=='PclEffects':
                    for rid,raw in rr:need(pc.setdefault(rid,raw)==raw,'conflicting embedded particle copies')
    need(pc.keys()==pr.keys() and len(pr)==310 and len(xr)==365 and len(xr.keys()-pr.keys())==60,'retail particle inventory')
    stats={};flags=set()
    for order,rows,payloads in (('<',pr,pc),('>',xr,{k:evidence.record(xa,xr,k) for k in xr})):
        classes=Counter();types=Counter()
        for k,raw in payloads.items():
            _,r=record(raw,k,order);classes.update(r.classes);types.update(r.types)
            if order=='<':flags.update(m[0] for m in r.materials)
        stats[order]={'records':len(rows),'emitters':sum(types.values()),'types':dict(types),'classes':dict(classes)}
    need(stats['<']['emitters']==1340 and stats['>']['emitters']==1749,'retail emitter census')
    need(all(f&0x7fffff==0 for f in flags),'PC material flag witness')
    material_witnesses=[];mapping={}
    if witnessed_materials:
        from particle_material_witnesses import derive, convert as project_materials
        mapping,material_witnesses=derive(pc,{k:evidence.record(xa,xr,k) for k in xr})
    rows=dict(pr);result=bytearray(4);names={};accepted=[];deferred=[]
    for k,(off,size,reserved) in sorted(pr.items(),key=lambda item:item[1][0]):
        raw=pc[k];need(off==len(result) and size==len(raw) and not reserved,'original particle extent')
        result.extend(raw);names[k]=raw[6:raw.index(0,6)]
    need(len(result)==639347,'original particle directory position')
    for k in sorted(xr.keys()-pr.keys()):
        raw=evidence.record(xa,xr,k);name=raw[6:raw.index(0,6)]
        projections=[]
        try:
            if witnessed_materials:
                payload,projections=project_materials(raw,k,mapping,flags,p['Textures'],p['Sounds'])
            else:payload=candidate(raw,k,flags,p['Textures'],p['Sounds'])
        except ValueError as err:
            deferred.append({'id':k,'name':name.decode('ascii'),'reason':str(err)});continue
        rows[k]=(len(result),len(payload),0);result.extend(payload);names[k]=name
        _,r=record(raw,k,'>')
        accepted.append({'id':k,'name':name.decode('ascii'),'source_sha256':sha(raw),'native_sha256':sha(payload),'discarded_low_flag_bits':[m[0]&0x7fffff for m in r.materials]})
        if witnessed_materials:accepted[-1]['material_projections']=projections
    expected=36 if witnessed_materials else 12
    need(len(accepted)==expected and len(deferred)==60-expected,'particle admission census')
    end=len(result);struct.pack_into('<I',result,0,end);result.extend(struct.pack('<I',len(rows)))
    for k in sorted(rows):result.extend(struct.pack('<III',k,*rows[k][:2])+names[k]+b'\0'+bytes(8))
    result.extend(bytes((-len(result))%32));footer(result,rows,'<',8)
    need(all(evidence.record(result,rows,k)==v for k,v in pc.items()),'original PC particle payload changed')
    index=index_with_particles(pi,p,rows)
    report={'format':'HulkPC-particle-candidate-v1','source_pins':PINS,'corpus':stats,'accepted':accepted,'deferred':deferred,'total':len(rows),'files':{'PCLEFFEC.ARC':sha(result),'index.ind':sha(index)},'original_directory_timestamps_recovered':False,'material_flag_normalization_runtime_verified':False,'installation_approved':False}
    if witnessed_materials:
        report.update(format='HulkPC-particle-material-projection-v1',material_graph_witnesses=material_witnesses,
                      material_signature_count=len(mapping),xbox_extra_layers_runtime_preserved=False)
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        (data/'PCLEFFEC.ARC').write_bytes(result);(data/'index.ind').write_bytes(index)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n');stage.rename(out)
    return report


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for k in PINS:parser.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    parser.add_argument('--out',type=Path,required=True)
    parser.add_argument('--witnessed-materials',action='store_true',help='opt-in PC material projections derived from original equal graph fields')
    a=parser.parse_args()
    report=build({k:getattr(a,k) for k in PINS},a.out,witnessed_materials=a.witnessed_materials)
    print(json.dumps({k:v for k,v in report.items() if k not in ('accepted','deferred')},indent=2))
