#!/usr/bin/env python3
"""Reproduce outline descriptors and pass metadata from exact prior banks."""
import argparse
import struct
from pathlib import Path
from collections import Counter
from audit_pc_descriptor_layout import descriptors, need, sha, PINS

C,S=0xde03c53c,0x5413a851

def build(raw):
    need(tuple(map(sha,raw[:5]))==PINS,'original generations')
    mat=raw[5]
    need(sha(mat)=='d33534af3c22f7b5bf1e7ccf3484570725ff6ff8fca00986d87ce9c70fb00c92','material bank')
    n,r=struct.unpack_from('<II',mat,12)
    need(mat[:8]==b'HSM3MAT1' and (n,r)==(2597,27132) and len(mat)==20+28*(n+r),'material extent')
    runs=list(struct.iter_unpack('<7I',mat[20+28*n:]))
    passes={(e,o):(m,runs[f:f+k]) for e,o,g,m,l,f,k in struct.iter_unpack('<7I',mat[20:20+28*n])}
    need(len(passes)==n,'pass identity')
    def fields(d):
        count,extent=struct.unpack_from('<HH',d,4)
        return extent//16,dict(zip(struct.unpack_from(f'<{count}I',d,28),struct.unpack_from(f'<{count}I',d,28+4*count)))
    for _,_,ds in descriptors(*raw[:2],'<',36):
        need(not ({C,S}&fields(ds[1])[1].keys()),'unexpected PC outline')
    out=bytearray(struct.pack('<8sI',b'OUTLFX01',152));stats=Counter();seen=set()
    for e,np,ds in descriptors(*raw[2:4],'>',233):
        d=ds[1];m,fs=fields(d);has=C in fs
        need(has==(S in fs),'outline pair')
        hits=0
        for o in range(np):
            slots,rr=passes[e,o];need(slots==m,'material slots');seen.add((e,o))
            named=[t for t in rr if t[-1] in (C,S)]
            if not named:continue
            need(has and fs[C]&~1023==0x13280400 and fs[S]&~1023==0x10220400,'source type')
            need(len(named)==2,'named run count')
            scale,color=named
            need(scale[:4]==(1,2,1,fs[S]&1023) and scale[4] in (21,145) and scale[5:]==(1,S),'scale route')
            need(color==(2,2,1,fs[C]&1023,23,1,C),'color route')
            stats[scale[4]]+=1;hits+=1
            out+=struct.pack('<4I',e,o,len(d),len(rr))+d+b''.join(struct.pack('<7I',*t) for t in rr)
        need(hits==int(has),'effect outline pass count')
    need(seen==passes.keys() and stats=={21:120,145:32},'original corpus census')
    return bytes(out)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    names=('pc-index','pc-effects','xb-index','xb-effects','pc-exe','material-runs')
    for name in (*names,'out'):p.add_argument('--'+name,type=Path,required=True)
    a=p.parse_args();b=build([getattr(a,x.replace('-','_')).read_bytes() for x in names])
    with a.out.open('xb') as f:f.write(b)
    print(len(b),sha(b))
