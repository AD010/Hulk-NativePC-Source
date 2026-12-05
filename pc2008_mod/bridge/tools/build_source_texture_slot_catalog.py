#!/usr/bin/env python3
"""Recover original typed texture-slot layouts from pinned USA ShaderEffects.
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
    (0x825f6d20,0x825f6d74,'b684ff48e8e4a8ceebcd12d134d3bbf561045f75ff9d849997e7d77d2784fd2a'),
    (0x8266a6f8,0x8266a768,'7be9e4a2ef3dcb74b66857600e1d4cef6fbc265e5f778fc188f0451c9c261d09'),
    (0x8266a5a0,0x8266a5fc,'0e76d954a40629ea67db84edb755da44ef39f25cbe707eb869771a9a3686e840'),
)
TYPES = ({0x100a}, {0x2a, 0x102a}, {0x4a})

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
        e,o,s0,s1,s2,first,count=struct.unpack_from('<7I',material,20+28*j)
        need(first+count<=len(runs) and (e,o) not in expected,'MAT1 extent')
        expected[e,o]=((s0,s1,s2), [r for r in runs[first:first+count] if r[1]==3])
    groups=[];fields=[];routes=0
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
        # Full source descriptor and record extent; every active route checked.
        layouts=[]
        for group in range(3):
            desc=take('IHH10B5H');need(desc[0]==group and desc[2]%16==0,'group')
            names=take(f'{desc[1]}I');types=take(f'{desc[1]}I')
            slots=desc[2]//16
            need(slots<=512,'slot capacity')
            selected=sorted((t&1023,t,k) for k,t in zip(names,types) if t>>16 in TYPES[group])
            need(len({f[0] for f in selected})==len(selected) and all(f[0]<slots for f in selected),'typed slot identity')
            layouts.append((slots,{slot:(encoded,key) for slot,encoded,key in selected}))
            groups.append((e,group,slots,len(fields),len(selected)))
            fields.extend(selected)
        for _ in range(h[5]):
            count,hashes=take('2I');take(f'{hashes}I');take(f'{4*count}I')
        need(pos==len(raw),'effect tail')
        for ordinal in range(len(passes)):
            sizes,rr=expected.pop((e,ordinal))
            need(tuple(x[0] for x in layouts)==sizes,'source block extent')
            for stage,rs,g,slot,reg,count,key in rr:
                need(stage in (1,2) and rs==3 and g<3 and count>0,'texture route')
                for j in range(count):
                    f=layouts[g][1].get(slot+j)
                    need(f is not None and (j!=0 or f[1]==key),'source texture slot type/name')
                    routes+=1
    need(not expected and len(groups)==699 and len(fields)==3976 and routes==4420,'source census')
    return (b'HSM3TSL1'+struct.pack('<III',1,len(groups),len(fields))+
            b''.join(struct.pack('<5I',*r) for r in groups)+
            b''.join(struct.pack('<3I',*r) for r in fields))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('index','effects','material','image','output'):p.add_argument(n,type=Path)
    a=p.parse_args();b=build(*(getattr(a,n).read_bytes() for n in PINS))
    with a.output.open('xb') as f:f.write(b)
    print(len(b),sha(b))
