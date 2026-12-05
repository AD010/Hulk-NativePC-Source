#!/usr/bin/env python3
"""Recover original pixel sampler records from pinned USA ShaderEffects.
No game resource extraction or native state approximation."""
import argparse
import hashlib
import struct
import zlib
from pathlib import Path

PINS = {
    'index': 'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
    'effects': 'c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd',
    'material': 'd33534af3c22f7b5bf1e7ccf3484570725ff6ff8fca00986d87ce9c70fb00c92',
    'image': 'aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29',
}
CODE = (
    (0x825f7f28,0x825f8044,'655fe72caba2c42f52e8abecdf292ad8a98840cd6267d91ef66b778954668d6f'),
    (0x825f84c0,0x825f8608,'d71990dfd7fda30b244b671bcc089d0022c792982c919cba496420727c23f3cd'),
    (0x825f8608,0x825f87b0,'ed5f1352db99c0b3de1904dad6d8fe7676ccb22a01fb1b1c68e54c3eae8fd57d'),
    (0x825f9d48,0x825f9e18,'5b71a07ea5964e6dae1ca93291c171f5d756b3aa4d15b7e106b471dfb86da613'),
    (0x825f6d20,0x825f6d74,'b684ff48e8e4a8ceebcd12d134d3bbf561045f75ff9d849997e7d77d2784fd2a'),
    (0x82675e00,0x82675f14,'59dfa7fe4d0cf638e31f31f5559e67e31982b8c9ca105454f459f49e6dbce3ac'),
    (0x82e30120,0x82e30190,'44c0a81d6465839dc77526492a60f2726865610e65013e24d0e386ec8bae2490'),
)

def need(ok, msg):
    if not ok: raise ValueError(msg)

def sha(b): return hashlib.sha256(b).hexdigest()

def build(index,effects,material,image):
    for name,data in zip(PINS,(index,effects,material,image)):
        need(sha(data)==PINS[name],name+' SHA256')
    for start,end,pin in CODE:
        need(sha(image[start-0x82000000:end-0x82000000])==pin,'original consumer code')
    need(struct.unpack_from('>I',index)[0]==52,'index header')
    offsets=struct.unpack_from('>53I',index,4)
    blocks=[(b,c) for a,b,c in zip(offsets[::2],offsets[1::2],offsets[2::2]) if index[a:b].split(b'\0')[0]==b'ShaderEffects']
    need(len(blocks)==1,'ShaderEffects group');b,c=blocks[0]
    n=struct.unpack_from('>I',index,b)[0];need(n==233 and c-b==4+16*n,'effect count')
    ids=struct.unpack_from('>233I',index,b+4)
    ext=[struct.unpack_from('>III',index,b+4+4*n+12*j) for j in range(n)]
    end=struct.unpack_from('<I',effects)[0];last=4
    for off,size,res in sorted(ext):
        need(not res and size and last<=off<=end-size,'archive extent');last=off+size
    need(last==end<=len(effects) and len(set(ids))==n,'archive identity')
    need(material[:8]==b'HSM3MAT1' and struct.unpack_from('<III',material,8)==(1,2597,27132),'MAT1 header')
    runs=[struct.unpack_from('<7I',material,20+2597*28+j*28) for j in range(27132)]
    expected={}
    for j in range(2597):
        e,o,_,_,_,first,count=struct.unpack_from('<7I',material,20+28*j)
        need(first+count<=len(runs) and (e,o) not in expected,'MAT1 extent')
        expected[e,o]={r[4]+k for r in runs[first:first+count] if r[0]==2 and r[1]==3 for k in range(r[5])}
    rows=[];flat=bytearray()
    for e,(off,size,_) in sorted(zip(ids,ext)):
        raw=effects[off:off+size];pos=0
        def take(fmt):
            nonlocal pos
            w=struct.calcsize('>'+fmt);need(pos+w<=len(raw),'effect extent')
            result=struct.unpack_from('>'+fmt,raw,pos);pos+=w;return result
        def name():
            nonlocal pos
            stop=raw.find(b'\0',pos,min(pos+257,len(raw)));need(stop>pos,'name extent')
            result=raw[pos:stop];pos=stop+1;return result
        need(zlib.crc32(name().upper())==e,'effect ID');h=take('6B4H')
        need(h[0]==h[1]==h[2]==h[5] and h[3]==3,'effect header')
        passes=[]
        for _ in range(h[0]): name();passes.append(take('IHH5B'))
        for _ in range(h[1]+h[2]):
            name();size,=take('I');need(0<size<=len(raw)-pos,'program extent');pos+=size
        for count,fmt in ((h[7]+h[8],'II4B'),(h[9]+h[4],'2H')):
            for _ in range(count):take(fmt)
        table=[take('4B') for _ in range(h[6])]
        # Consume the complete original record, not a heuristic search for bytes.
        for group in range(3):
            desc=take('IHH10B5H');need(desc[0]==group,'group');take(f'{2*desc[1]}I')
        for _ in range(h[5]):
            count,hashes=take('2I');take(f'{hashes}I');take(f'{4*count}I')
        need(pos==len(raw),'effect tail')
        for ordinal,p in enumerate(passes):
            start,count=p[1],p[-2];need(start+count<=len(table),'sampler extent')
            ss=table[start:start+count];regs={s[0] for s in ss}
            need(len(regs)==len(ss) and all(s[0]<16 and s[1] in (0,1,3) and s[2]<2 and s[3]<2 for s in ss),'sampler fields')
            need(regs==expected.pop((e,ordinal)),'source pixel texture routes')
            rows.append((e,ordinal,len(flat)//4,count))
            for s in ss:flat.extend(s)
    need(not expected and len(rows)==2597 and len(flat)==4419*4,'source census')
    return b'HSM3SSP1'+struct.pack('<III',1,len(rows),len(flat)//4)+b''.join(struct.pack('<4I',*x) for x in rows)+flat

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('index','effects','material','image','output'):p.add_argument(n,type=Path)
    a=p.parse_args();b=build(*(getattr(a,n).read_bytes() for n in PINS))
    with a.output.open('xb') as f:f.write(b)
    print(len(b),sha(b))
