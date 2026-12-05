#!/usr/bin/env python3
"""Recover all original USA texture fetch signs without changing assets.

Source signs are not native DDS eligibility or evidence of a live pass.
HSM3SGN2 extends the pinned 1328-entry HSM3SGN1 without altering it.
"""
import argparse
from collections import Counter
import hashlib
import mmap
from pathlib import Path
import struct

INDEX='ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
TEXTURES='fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e'
OLD='7f9a24512cf1f8a9c1a2d9dba9f8b05a41d4a6e76f7781811c62441c7a01aa88'
OUTPUT='58ae75638c9d82834f5bfd39182ada8378ad45a3409eda7754f4a044c3e668c3'
MODES={(0,0,0,0):0,(3,3,3,0):1,(1,1,1,1):2}

def need(ok,why):
    if not ok:raise ValueError(why)

def sha(raw):return hashlib.sha256(raw).hexdigest()

def build(index,textures,old):
    ib=index.read_bytes();ob=old.read_bytes()
    need(sha(ib)==INDEX and sha(ob)==OLD,'original table identity')
    need(ib[:4]==struct.pack('>I',52) and len(ib)==534176,'original index')
    offsets=struct.unpack_from('>53I',ib,4)
    need(offsets[0]==216 and offsets[-1]==len(ib)-4 and all(a<b for a,b in zip(offsets,offsets[1:])),'index extent')
    rows=None
    for a,p,b in zip(offsets[::2],offsets[1::2],offsets[2::2]):
        if ib[a:p].rstrip(b'\0')!=b'Textures':continue
        n,=struct.unpack_from('>I',ib,p)
        need(rows is None and n==6669 and b-p==4+16*n,'texture index extent')
        ids=struct.unpack_from('>6669I',ib,p+4)
        need(all(a<b for a,b in zip(ids,ids[1:])),'texture ID order')
        rows=dict(zip(ids,struct.iter_unpack('>3I',ib[p+4+4*n:b])))
    need(rows is not None,'missing texture table')
    result={}
    with textures.open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as data:
        need(sha(data)==TEXTURES,'USA texture archive identity')
        for key,(off,n,z) in rows.items():
            need(key and not z and off>=4 and n>=56 and n<=len(data)-off and data[off:off+4]==b'LFXT','texture record extent')
            w,=struct.unpack_from('>I',data,off+n-24)
            mode=tuple((w>>(2+2*i))&3 for i in range(4))
            need(mode in MODES,'unsupported source signs')
            result[key]=MODES[mode]
    need(Counter(result.values())=={0:2756,1:3897,2:16},'source sign census')
    need(ob[:16]==b'HSM3SGN1'+struct.pack('<2I',1,1328),'old sign table')
    need(all(result[k]==v for k,v in struct.iter_unpack('<2I',ob[16:])),'old sign table mismatch')
    raw=b'HSM3SGN2'+struct.pack('<2I',2,len(result))+b''.join(struct.pack('<2I',k,v) for k,v in sorted(result.items()))
    need(sha(raw)==OUTPUT,'output sign identity')
    return raw

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('index','textures','old','out'):p.add_argument('--'+n,type=Path,required=True)
    a=p.parse_args();out=a.out.resolve()
    need(not out.exists() and all(out!=v.resolve() for v in (a.index,a.textures,a.old)),'new private output required')
    raw=build(a.index,a.textures,a.old)
    out.parent.mkdir(parents=True,exist_ok=True)
    with out.open('xb') as f:f.write(raw)
    print('6669 source texture sign identities; no native DDS or gameplay claim')
