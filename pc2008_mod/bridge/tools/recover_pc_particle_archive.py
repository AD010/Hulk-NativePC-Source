#!/usr/bin/env python3
"""Reconstruct native PCLEFFEC.ARC from original PC embedded Dataset records.
Payloads and index offsets are exact. Original directory timestamps are not
recoverable from Dataset records; new directory timestamps are zeroed.
Private output only; no Xbox conversion or installation approval.
"""
import argparse
import json
import mmap
from pathlib import Path
import struct
import sys
import tempfile
import zlib

import build_hulk_pc_bridge as world
sys.path.insert(0, str(Path(__file__).resolve().parents[2]/'tools'))
from pc_dataset_codec import decode, need

PC_DATASETS='c7bd0931931d9a7fa947607e59727624b00f6aadef5e09c45fe395a171771fd3'


def pack_particles(rows, particles):
    need(set(rows)==set(particles),'incomplete original PC particle corpus')
    payload=bytearray(4)
    names={}
    for key,(off,size,reserved) in sorted(rows.items(),key=lambda entry:entry[1][0]):
        raw=particles[key]
        need(off==len(payload) and size==len(raw) and not reserved,
             'original particle extent or gap')
        end=raw.find(b'\0',6,246)
        need(raw[:6]==b'\x01\0\0\0\0\0' and end>6,'original PC particle header')
        name=raw[6:end]
        need(all(32<=c<127 for c in name) and zlib.crc32(name.upper())==key,
             'original PC particle name')
        names[key]=(name,b'\0'*8)
        payload.extend(raw)
    directory=len(payload)
    payload.extend(world.pack_arc_footer(rows,names,directory))
    struct.pack_into('<I',payload,0,directory)
    need(world.parse_arc_footer(payload,rows)==(directory,names),'particle directory roundtrip')
    need(all(payload[o:o+n]==particles[k] for k,(o,n,_) in rows.items()),'particle payload drift')
    return bytes(payload)


def recover(index,datasets,out):
    index,datasets,out=map(lambda x:Path(x).resolve(),(index,datasets,out))
    root=Path(__file__).resolve().parents[3]
    need(not out.exists() and all(out!=p and p not in out.parents and out not in p.parents
                                  for p in (root,index,datasets)), 'private new output required')
    raw=index.read_bytes();need(world.hash256(raw)==world.SHA256_PC_INDEX,'original PC index identity')
    groups=dict(world.parse_index(raw));particles={}
    with datasets.open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as arc:
        need(world.hash256(arc)==PC_DATASETS,'original PC datasets identity')
        world.parse_arc_footer(arc,groups['Datasets'])
        for key,(off,size,reserved) in groups['Datasets'].items():
            need(not reserved and off>=4 and size>0 and off+size<=len(arc),'dataset extent')
            _,embedded=decode(arc[off:off+size],'<',groups,key)
            for _,group,records in embedded:
                if group=='PclEffects':
                    for rid,record in records:
                        need(particles.setdefault(rid,record)==record,'conflicting embedded particle copies')
    need(len(particles)==310,'original particle count')
    result=pack_particles(groups['PclEffects'],particles)
    directory=struct.unpack_from('<I',result)[0]
    need(directory==639347,'original particle payload extent')
    report={'format':'HulkPC-recovered-particle-archive-v1','records':len(particles),
            'payload_bytes':directory-4,'archive_bytes':len(result),'sha256':world.hash256(result),
            'original_index_sha256':world.SHA256_PC_INDEX,'original_datasets_sha256':PC_DATASETS,
            'original_payloads_and_offsets_verified':True,'original_directory_timestamps_recovered':False,
            'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        (data/'PCLEFFEC.ARC').write_bytes(result);(data/'index.ind').write_bytes(raw)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
        stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('index','datasets','out'):p.add_argument('--'+name,type=Path,required=True)
    a=p.parse_args();print(json.dumps(recover(a.index,a.datasets,a.out),indent=2))
