#!/usr/bin/env python3
"""Recheck retained generation17 against the authenticated source stage bank.
Writes an optional private test stream of actual archive records, no conversion.
"""
import argparse
import collections
import hashlib
import json
from pathlib import Path
import struct
import zlib

PINS = {
    "HSM3BST1.bin": "8ae4d7b0cde9bb73f949f5c4f85dbca1436ff55152c628e0047211256126d538",
    "canonical_qds.bin": "9a82e669a4735bc5b7696d05e592c8b888b3f8b1ac2ebeb80f564b7c53fa8015",
    "index.ind": "236e6966b4976f92a6a0323a89f165bff6499dbfd2439292b4be2c95e2c57c3e",
    "QUICKDAT.ARC": "bffc0905955765f27ba79366cc874f82ee1f78b655d964f2635a7aa0a5bcb48c",
}

def need(ok, reason):
    if not ok:
        raise ValueError(reason)

def read(path, key):
    data = Path(path).read_bytes()
    need(hashlib.sha256(data).hexdigest() == PINS[key], key + " identity")
    return data

def groups(data):
    need(struct.unpack_from("<I", data)[0] == 52, "index groups")
    offsets = struct.unpack_from("<53I", data, 4)
    need(offsets[0] >= 216 and offsets[-1] <= len(data) and
         all(a <= b for a,b in zip(offsets,offsets[1:])), "index offsets")
    result = {}
    for a,b,c in zip(offsets[::2],offsets[1::2],offsets[2::2]):
        name = data[a:b].split(b"\0",1)[0].decode("ascii")
        count, = struct.unpack_from("<I",data,b)
        need(name not in result and c-b==4+16*count,"index layout")
        ids = struct.unpack_from(f"<{count}I",data,b+4)
        need(len(set(ids))==count,"index keys")
        result[name] = {k:struct.unpack_from("<III",data,b+4+4*count+12*i)
                        for i,k in enumerate(ids)}
    return result

def audit(bank, source, index, archive):
    need(bank[:8] == b"HSM3BST1" and struct.unpack_from("<4I",bank,8)==(1,818,1709,0)
         and len(bank)==24+818*80+1709*64,"catalog header")
    target = groups(index)
    rows=target["QuickDatas"]
    end=struct.unpack_from("<I",archive)[0]
    need(end==max(off+n for off,n,_ in rows.values())<=len(archive),"archive extent")
    previous=4
    for off,n,reserved in sorted(rows.values()):
        need(not reserved and n>0 and off>=previous and off+n<=end,"archive row")
        previous=off+n
    cursor=first_stage=prior=0
    report=collections.Counter()
    missing_models=set()
    fixture=bytearray()
    for i in range(818):
        at=24+80*i
        qd,first,count,size=struct.unpack_from("<4I",bank,at)
        need(qd>prior and first==first_stage and count>0 and first+count<=1709 and
             cursor+size<=len(source),"catalog record")
        prior=qd;first_stage+=count
        canonical=source[cursor:cursor+size];cursor+=size
        need(hashlib.sha256(canonical).digest()==bank[at+48:at+80],"canonical identity")
        models,havoks=set(),set()
        for stage in range(first,first+count):
            offset,model,havok,_,_,_=struct.unpack_from("<6I",bank,24+818*80+64*stage)
            need(offset+72+92<=size and struct.unpack_from("<2I",canonical,72+offset+44)==(model,havok),
                 "canonical stage")
            if model:models.add(model)
            if havok:havoks.add(havok)
        absent=models-target["Models"].keys()
        need(havoks<=target["Havoks"].keys(),"nonmodel dependency")
        missing_models.update(absent)
        closed=not absent
        off,n,_=rows.get(qd,(0,0,0))
        actual=archive[off:off+n]
        label="exact" if actual==canonical else "different" if n else "missing"
        report[("closed_" if closed else "blocked_")+label]+=1
        name=canonical[40:72].split(b"\0",1)[0]
        report["header_name_crc_mismatches"]+=zlib.crc32(name.upper())!=qd
        fixture.extend(struct.pack("<II",qd,n));fixture.extend(actual)
    need(cursor==len(source) and first_stage==1709,"corpus extent")
    need(report=={"closed_exact":228,"closed_different":110,"blocked_different":46,
                 "blocked_missing":434,"header_name_crc_mismatches":205} and
         len(missing_models)==812,"generation17 census drift")
    return dict(report,missing_models=len(missing_models),direct_closures=338,
                runtime_verified=False),bytes(fixture)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--bank",type=Path,required=True)
    p.add_argument("--canonical",type=Path,required=True)
    p.add_argument("--generation",type=Path,required=True)
    p.add_argument("--private-test-stream",type=Path)
    a=p.parse_args()
    report,fixture=audit(read(a.bank,"HSM3BST1.bin"),read(a.canonical,"canonical_qds.bin"),
                         read(a.generation/"index.ind","index.ind"),
                         read(a.generation/"QUICKDAT.ARC","QUICKDAT.ARC"))
    if a.private_test_stream:
        path=a.private_test_stream.resolve()
        repo=Path(__file__).resolve().parents[2]
        need(path!=repo and repo not in path.parents,"private output outside source tree required")
        with path.open("xb") as f:f.write(fixture)
    print(json.dumps(report,indent=2,sort_keys=True))

if __name__=="__main__":
    main()
