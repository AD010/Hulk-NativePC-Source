#!/usr/bin/env python3
"""Verify original Xbox EXPAND light-direction maps against pinned PC DDS.
Independent vectorized tile readback, no game file modification.
"""
import argparse
import bisect
from contextlib import ExitStack
import hashlib
import json
import mmap
from pathlib import Path
import struct
import zlib

import numpy as np

XB_INDEX = 'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
XB_TEXTURES = 'fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e'
XB_STREAMS = '4e49b38f7357f37b8563653e928a034ec3bdb3f77bf533ec0acad5e5a4c76229'
SIGNS = '7f9a24512cf1f8a9c1a2d9dba9f8b05a41d4a6e76f7781811c62441c7a01aa88'
GENERATIONS = {
    'dbea2c07e56e02dccc8263d2ee38bdf1f8a3ea96d8b712515a300a0c1325daa5':
        ('74f457f1f6c4aed21ebd6b376ee503e841229d97dc5c127936dae75dc3fddb5c',1452233408),
    'fd058d5e16f133b995bac366828e35c5d94681ff8db090f9fa9e39ca90115b3c':
        ('0527b730296e742f8a0a3fc80d9acf3238ec61c39cf3047495c50ec466c5838c',1461133856),
}
HD_DIRECTORY = 'd3889c6682afaf4996e76de7294b4289839be3b7406fe49706d0be27624c5136'

def need(ok, why):
    if not ok:
        raise ValueError(why)

def sha(b):
    return hashlib.sha256(b).hexdigest()

def groups(b):
    need(len(b)==534176 and struct.unpack_from('>I',b)[0]==52,'index identity')
    off=struct.unpack_from('>53I',b,4)
    need(off[0]==216 and off[-1]==len(b)-4 and all(a<c for a,c in zip(off,off[1:])),'index extent')
    out={}
    for a,p,c in zip(off[::2],off[1::2],off[2::2]):
        name=b[a:p].rstrip(b'\0').decode('ascii')
        n=struct.unpack_from('>I',b,p)[0]
        need(c-p==4+16*n and name not in out,'index group')
        ids=struct.unpack_from('>%dI'%n,b,p+4)
        need(all(a<c for a,c in zip(ids,ids[1:])),'index order')
        out[name]=dict(zip(ids,struct.iter_unpack('>3I',b[p+4+4*n:c])))
    return out

def record(data,table,k):
    o,n,z=table[k]
    need(not z and o>=4 and n>=52 and o+n<=len(data),'source record extent')
    return data[o:o+n]

def storage(w,h):
    need(0<w<=8192 and 0<h<=8192,'dimensions')
    return (w+31)&~31,(h+31)&~31

def untile(raw,w,h,pitch,rows,px=0):
    need(len(raw)==pitch*rows*8 and px+w<=pitch and h<=rows,'FP16 tile extent')
    x=np.arange(px,px+w,dtype=np.uint64)[None,:]
    y=np.arange(h,dtype=np.uint64)[:,None]
    v=(((((y>>5)*(pitch>>5)+(x>>5))<<6)|(((y>>1)&7)<<3)|(x&7))<<3)
    bank=(y>>4)&1
    pipe=((x>>3)&3)^(((y>>3)&1)<<1)
    addr=((y&1)<<4)|(pipe<<6)|(bank<<11)|(v&15)|(((v>>4)&1)<<5)|(((v>>5)&7)<<8)|((v>>8)<<12)
    need(addr.max()+8<=len(raw) and np.all(addr%8==0) and np.unique(addr).size==w*h,'FP16 tile alias')
    return np.frombuffer(raw,dtype='<u8')[addr//8].tobytes(),addr

def descriptor(raw):
    d=struct.unpack('>13I',raw[-52:])
    need(d[:7]==(3,1,0,0,0,0xffff0000,0xffff0000) and d[8]==29 and d[10]==0xd11
         and d[7]&1023==0x156 and d[12]&4095==0xa00 and d[9]>>26==0,'source signed EXPAND descriptor')
    return d,(d[9]&8191)+1,((d[9]>>13)&8191)+1

def decode(raw,key,streams,stream_index):
    z=raw.index(0,4);name=raw[4:z];a=z+1
    need(raw[:4]==b'LFXT' and zlib.crc32(name.upper())==key,'texture owner')
    d,rw,rh=descriptor(raw)
    n=struct.unpack_from('>I',raw,a+13)[0]
    pitch,rows=storage(rw,rh);size=pitch*rows*8
    need(struct.unpack_from('>I',raw,a+17)[0]==size and ((d[7]>>22)&511)*32==pitch,'resident extent')
    sk=zlib.crc32(name.upper()+b'_STREAM')
    levels=[];stream=None;w,h=rw,rh
    if sk in stream_index:
        stream=record(streams,stream_index,sk);sd,w,h=descriptor(stream)
        count=raw[a+30]
        need(count==2 and n==1 and (w,h)==(rw<<2,rh<<2) and sd[11]==64
             and struct.unpack_from('>I',raw,a+22)[0]==sk,'stream owner')
        outer=a+31+8*count;cursor=4
        for i in range(count):
            mw,mh=w>>i,h>>i;p,r=storage(mw,mh);s=p*r*8
            need(struct.unpack_from('>I',raw,a+31+8*i)[0]==s and cursor+s<=len(stream)-52,'stream mip extent')
            levels.append(untile(stream[cursor:cursor+s],mw,mh,p,r)[0]);cursor+=s
        need(cursor==len(stream)-52,'stream tail')
    else:
        need(n==2 and (rw,rh)==(8,8),'packed mip extent');outer=a+18+4*n
    need(outer+8+size+52==len(raw),'resident tail')
    resident=raw[outer+8:-52]
    if n==1:
        levels.append(untile(resident,rw,rh,pitch,rows)[0])
    else:
        seen=set()
        for i in range(n):
            pixels,addresses=untile(resident,rw>>i,rh>>i,pitch,rows,16>>i)
            addresses=set(addresses.ravel().tolist())
            need(not seen&addresses,'packed mip alias');seen.update(addresses);levels.append(pixels)
    return name,w,h,levels,stream

def audit(index,textures,streams,signs,catalog,hd,parts):
    ib=index.read_bytes();sg=signs.read_bytes();cat=catalog.read_bytes()
    need(sha(ib)==XB_INDEX and sha(sg)==SIGNS and sha(cat) in GENERATIONS,'source table identity')
    need(sg[:16]==b'HSM3SGN1'+struct.pack('<2I',1,1328),'source sign header')
    ids=[k for k,v in struct.iter_unpack('<II',sg[16:]) if v==2]
    need(len(ids)==len(set(ids))==15,'signed source census')
    expected,size=GENERATIONS[sha(cat)]
    need(cat[:56]==b'HSM3TEX1'+struct.pack('<IIQ',1,1328,size)+bytes.fromhex(expected),'catalog header')
    native={r[0]:r for r in struct.iter_unpack('<7I32s',cat[56:])}
    h=hd.read_bytes()[:16+60*53]
    need(sha(h)==HD_DIRECTORY,'HD override directory identity')
    need(not set(ids)&{r[0] for r in struct.iter_unpack('<7I32s',h[16:])},'unexpected signed override')
    g=groups(ib)
    with ExitStack() as stack:
        def mapped(p):
            return stack.enter_context(mmap.mmap(stack.enter_context(p.open('rb')).fileno(),0,access=mmap.ACCESS_READ))
        x=mapped(textures);s=mapped(streams);maps=[mapped(p) for p in parts]
        need(sha(x)==XB_TEXTURES and sha(s)==XB_STREAMS,'original archive SHA')
        ends=[0];digest=hashlib.sha256()
        for m in maps:
            for pos in range(0,len(m),8<<20):digest.update(m[pos:pos+(8<<20)])
            ends.append(ends[-1]+len(m))
        need(ends[-1]==size and digest.hexdigest()==expected,'native archive SHA')
        def read(off,n):
            need(0<=off<size and 0<n<=size-off,'native DDS extent')
            out=bytearray()
            while n:
                i=bisect.bisect_right(ends,off)-1
                count=min(n,ends[i+1]-off);out.extend(maps[i][off-ends[i]:off-ends[i]+count]);off+=count;n-=count
            return bytes(out)
        result=[]
        for k in ids:
            raw=record(x,g['Textures'],k);name,w,h,levels,stream=decode(raw,k,s,g['TexStreams'])
            _,off,n,fmt,cw,ch,nlevels,pin=native[k]
            dds=read(off,n);hdr=struct.unpack_from('<31I',dds,4)
            need(dds[:4]==b'DDS ' and sha(dds)==pin.hex() and (fmt,cw,ch,nlevels)==(113,w,h,len(levels))
                 and (hdr[20],hdr[3],hdr[2],hdr[6])==(113,w,h,len(levels))
                 and dds[128:]==b''.join(levels),'FP16 payload differs: '+name.decode('ascii'))
            result.append(dict(id=k,name=name.decode('ascii'),width=w,height=h,mips=len(levels),
                               texels=sum(len(v)//8 for v in levels),dds_sha256=pin.hex(),
                               source_sha256=sha(raw),stream_sha256=sha(stream) if stream else None))
    need(sum(r['mips'] for r in result)==38 and sum(r['texels'] for r in result)==6559280,'mip census')
    return dict(format='HulkPC-source-signed-FP16-readback-v1',maps=len(result),mips=38,texels=6559280,
                archive_sha256=expected,catalog_sha256=sha(cat),records=result,game_verified=False)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('index','textures','streams','signs','catalog','hd'):
        p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--parts',type=Path,nargs='+',required=True)
    args=p.parse_args();print(json.dumps(audit(**vars(args)),indent=2))
