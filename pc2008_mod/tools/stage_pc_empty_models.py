#!/usr/bin/env python3
"""Append only authored meshless Xbox models with exact native PC body witnesses.

This restores resource IDs, not visible geometry. Nonempty models and the two
unwitnessed empty body variants are excluded. Original PC records stay intact.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'bridge'/'tools'))
import build_hulk_pc_bridge as world
import audit_pc_world_witnesses as evidence
from audit_model_material_layout import surfaces, PINS, need
from model_mesh_groups import read
from model_footer_codec import convert, SIZE

KEYS=('pc_index','pc_models','xb_index','xb_models')


def sha(raw):return hashlib.sha256(raw).hexdigest()


def empty_body(raw,key,order,textures):
    name,start,materials=surfaces(raw,key,order,textures)
    end,groups=read(raw,start,order,len(materials))
    if materials or groups or len(raw)-end!=SIZE:return None
    z=raw.index(0,6);kind=raw[z+1:z+2]
    need(raw[z+2:end]==struct.pack(order+'IfI',0,1.0,0),'empty model prefix')
    tail=convert(raw[end:],order,'<')
    need(convert(tail,'<',order)==raw[end:],'empty model footer roundtrip')
    return name.encode('ascii'),kind+struct.pack('<IfI',0,1.0,0)+tail


def select(pc,xb,pa,xa):
    witnesses=Counter();counts=Counter();new={};deferred=[]
    for k in pc['Models']:
        r=evidence.record(pa,pc['Models'],k);item=empty_body(r,k,'<',pc['Textures'])
        if item is not None:witnesses[item[1]]+=1
    need(sorted(witnesses.values())==[3,251],'original PC empty model witnesses')
    for k in sorted(xb['Models']):
        raw=evidence.record(xa,xb['Models'],k);item=empty_body(raw,k,'>',xb['Textures'])
        if item is None:continue
        counts['source']+=1;name,body=item
        if body not in witnesses:
            deferred.append(k);continue
        native=b'\x01\0\0\0\0\0'+name+b'\0'+body
        need(empty_body(native,k,'<',pc['Textures'])==item,'native empty model roundtrip')
        counts['witnessed']+=1
        if k in pc['Models']:
            counts['shared_identical']+=native==evidence.record(pa,pc['Models'],k)
            continue
        new[k]=(name,native,witnesses[body],sha(raw))
    need(counts=={'source':334,'witnessed':332,'shared_identical':54} and
         set(deferred)=={0xa6cca2c7,0xd2282d7f} and len(new)==273,'empty model census drift')
    return new,dict(counts),deferred


def pack(original,arc,additions):
    end,names=world.parse_arc_footer(arc,original);rows=dict(original);result=bytearray(arc[:end]);records=[]
    for k,(name,raw,count,source_sha) in sorted(additions.items()):
        need(k not in rows and evidence.crc(name)==k,'empty model identity')
        rows[k]=(len(result),len(raw),0);names[k]=(name,bytes(8));result.extend(raw)
        records.append({'id':k,'name':name.decode('ascii'),'pc_body_witnesses':count,'source_sha256':source_sha,'native_sha256':sha(raw),'visible_geometry':False})
    directory=len(result);result.extend(world.pack_arc_footer(rows,names,directory));struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,rows)
    need(result[4:end]==arc[4:end] and all(rows[k]==v for k,v in original.items()),'original PC models changed')
    for k,(_,raw,_,_) in additions.items():need(evidence.record(result,rows,k)==raw,'empty model archive roundtrip')
    return bytes(result),rows,records


def prepare(paths,out):
    paths={k:Path(paths[k]).resolve() for k in KEYS};out=Path(out).resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,*paths.values())),'private new output required')
    raw={k:p.read_bytes() for k,p in paths.items()};need(all(sha(raw[k])==PINS[k] for k in KEYS),'original model generation identity')
    groups=world.parse_index(raw['pc_index']);pc=dict(groups);xb=evidence.groups(raw['xb_index'],'>');pa=raw['pc_models'];xa=raw['xb_models']
    evidence.checked_arc(pa,pc['Models']);evidence.checked_arc(xa,xb['Models'])
    additions,counts,deferred=select(pc,xb,pa,xa);arc,rows,records=pack(pc['Models'],pa,additions)
    merged=[(g,rows if g=='Models' else r) for g,r in groups];index=world.pack_index(merged)
    need(world.parse_index(index)==merged and len(rows)==2096,'model index roundtrip')
    report={'format':'HulkPC-authored-empty-model-additions-v1','source_pins':{k:PINS[k] for k in KEYS},'counts':counts,'added':len(records),'total':len(rows),'deferred_ids':deferred,'files':{'MODELS.ARC':sha(arc),'index.ind':sha(index)},'records':records,'visible_geometry_added':0,'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        (data/'MODELS.ARC').write_bytes(arc);(data/'index.ind').write_bytes(index);(stage/'report.json').write_text(json.dumps(report,indent=2)+'\n');stage.rename(out)
    return {k:v for k,v in report.items() if k!='records'}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in KEYS:p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    p.add_argument('--out',type=Path,required=True);a=p.parse_args();print(json.dumps(prepare(vars(a),a.out),indent=2))
