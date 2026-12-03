#!/usr/bin/env python3
"""Reconstruct a PC surface resource candidate from the original Xbox archive.
The original PC enum table authenticates 11 supported source IDs; hulkflesh
requires additional PC engine support. Original PC archive is optional for
reconstruction, mandatory for an append-only output preserving its metadata.
No installation approval or live-game claims.
"""
import argparse
import json
import struct
import sys
import tempfile
from pathlib import Path
import zlib

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'bridge'/'tools'))
import build_hulk_pc_bridge as world
import audit_pc_world_witnesses as evidence
from stage_pc_skeleton_archive import xbox_directory, need, sha, PC_INDEX, XB_INDEX

EXE_SHA='6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233'
XB_ARC_SHA='432da3cfab0c2adc268afd49831360c8bfd90933630718702582b1681de4c1a9'
LOOKUP=bytes.fromhex('8b4c240483f90db8b8f77c0077078b048d18c38400c20400')


def pc_types(exe):
    need(sha(exe)==EXE_SHA and exe[0x6b90:0x6b90+len(LOOKUP)]==LOOKUP,'original PC surface lookup witness')
    result={}
    for value,va in enumerate(struct.unpack_from('<14I',exe,0x44b318)):
        if va==0:
            need(value==13,'unexpected empty PC enum entry');continue
        off=va-0x7cc000+0x3cb200
        need(0x3cb200<=off<0x44b000,'PC enum name address')
        z=exe.find(b'\0',off,min(off+64,len(exe)))
        need(z>off,'PC enum name');name=exe[off:z].lower()
        need(name.isalpha() and name not in result,'duplicate PC enum')
        result[name]=value
    need(len(result)==13 and result[b'flesh']==5 and result[b'cloth']==7,'PC surface types')
    return result


def prepare(exe,pc_index,xbox_index,xbox_arc,out,pc_arc=None):
    binary,pi,xi,xa=(Path(p).read_bytes() for p in (exe,pc_index,xbox_index,xbox_arc))
    need((sha(pi),sha(xi),sha(xa))==(PC_INDEX,XB_INDEX,XB_ARC_SHA),'original surface generation')
    types=pc_types(binary);pg=world.parse_index(pi);base=dict(pg)['SurfaceDatas'];xr=evidence.groups(xi,'>')['SurfaceDatas']
    names=xbox_directory(xa,xr);accepted={};rejected=[]
    for key,row in xr.items():
        name=names[key];payload=evidence.record(xa,xr,key)
        need(len(payload)==4 and key==zlib.crc32(name.upper()),'surface payload identity')
        value,=struct.unpack('<I',payload) # The Xbox payload itself is LE; only its ARC directory is BE.
        if types.get(name.lower())==value:accepted[key]=(name,payload)
        else:rejected.append({'id':key,'name':name.decode('ascii'),'value':value})
    need(len(base)==9 and len(accepted)==11 and base.keys()<=accepted.keys() and rejected==[{'id':0xe1006fc3,'name':'hulkflesh','value':13}],'surface corpus coverage')
    if pc_arc is not None:
        original=Path(pc_arc).read_bytes();end,footer=world.parse_arc_footer(original,base)
        need(world.pack_arc_footer(base,footer,end)==original[end:],'PC surface directory roundtrip')
        need(all(evidence.record(original,base,k)==accepted[k][1] and footer[k][0].lower()==accepted[k][0].lower() for k in base),'original PC surface value disagreement')
        result=bytearray(original[:end]);original_sha=sha(original)
    else:
        end=max(o+s for o,s,_ in base.values());result=bytearray(end);footer={};original_sha=None
        for key,(off,size,reserved) in base.items():
            need(size==4 and not reserved,'PC surface extent');name,payload=accepted[key]
            result[off:off+size]=payload;footer[key]=(name,b'\0'*8)
    rows=dict(base)
    for key in sorted(accepted.keys()-base.keys()):
        name,payload=accepted[key];rows[key]=(len(result),4,0);result.extend(payload);footer[key]=(name,b'\0'*8)
    directory=len(result);result.extend(world.pack_arc_footer(rows,footer,directory));struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,rows)
    need(all(rows[k]==v for k,v in base.items()) and all(evidence.record(result,rows,k)==v[1] for k,v in accepted.items()),'packed surface values')
    if pc_arc is not None:need(result[4:end]==original[4:end],'original PC payload changed')
    groups=[(n,rows if n=='SurfaceDatas' else r) for n,r in pg];idx=world.pack_index(groups)
    need(world.parse_index(idx)==groups,'surface index roundtrip')
    out=Path(out).resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and out!=root and root not in out.parents,'private new output required')
    out.parent.mkdir(parents=True,exist_ok=True)
    report={'format':'HulkPC-surface-candidate-v1','supported':len(accepted),'original_pc_records':len(base),'added':2,
            'unsupported':rejected,'original_pc_arc_sha256':original_sha,'original_pc_preserved':pc_arc is not None,
            'files':{'SURFACED.ARC':sha(result),'index.ind':sha(idx)},'runtime_verified':False,'installation_approved':False}
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        (data/'SURFACED.ARC').write_bytes(result);(data/'index.ind').write_bytes(idx)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','pc-index','xbox-index','xbox-arc','out'):p.add_argument('--'+n,type=Path,required=True)
    p.add_argument('--pc-arc',type=Path)
    a=p.parse_args();print(json.dumps(prepare(a.exe,a.pc_index,a.xbox_index,a.xbox_arc,a.out,a.pc_arc),indent=2))
