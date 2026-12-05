#!/usr/bin/env python3
"""Build a private catalog of exact native DDS extents for Metal/Plastic.
Use the authenticated Category 8/9/10 or explicit private 181 generation. No texture re-encoding.
"""
import argparse
import bisect
import hashlib
import mmap
from contextlib import ExitStack
from pathlib import Path
import struct
import tempfile
import zlib
INDEX_SHA = 'c11276fbd2adb393b5e4528fe754e454ac6aa274bd204a0cbe9f751a7a59c6e2'
ARC_SHA = '74f457f1f6c4aed21ebd6b376ee503e841229d97dc5c127936dae75dc3fddb5c'
WIRE_SHA = '0a6e9d2c4f125402abd47450a83ae843c5d0735554e7d4dc6cdc76c93454ea56'
OUTPUT_SHA = 'dbea2c07e56e02dccc8263d2ee38bdf1f8a3ea96d8b712515a300a0c1325daa5'

def need(ok, message):
    if not ok:
        raise ValueError(message)

def sha(b):
    return hashlib.sha256(b).hexdigest()

GENERATIONS = {
    8: (INDEX_SHA, ARC_SHA, 1452233408, 0x568a78ae, OUTPUT_SHA),
    9: ('3ae54add63c96093ab2c4a1fc2dc55d7782d512e3650ded3e7f0133c780607ce',
        '0527b730296e742f8a0a3fc80d9acf3238ec61c39cf3047495c50ec466c5838c',
        1461133856, 0x57124812,
        'fd058d5e16f133b995bac366828e35c5d94681ff8db090f9fa9e39ca90115b3c'),
}
# Both later indexes have the exact Category 9 texture group and ARC.
GENERATIONS[10] = ('a5cfe50f121cc4513d940f712dc630527181b7967d9b4c8d8d36b5ba14b3dd8d', *GENERATIONS[9][1:])
GENERATIONS[11] = ('4329cf04b98d7010108501770ad2be1638b96655ac2633b19ceb8e13d4a81b6f', *GENERATIONS[9][1:])

def build(index, wire, parts, category=8):
    need(category in GENERATIONS,'unsupported generation')
    index_sha, arc_sha, archive_bytes, archive_footer, output_sha = GENERATIONS[category]
    need(sha(index)==index_sha and sha(wire)==WIRE_SHA,'source identity')
    offsets=struct.unpack_from('<53I',index,4)
    need(struct.unpack_from('<I',index)[0]==52 and offsets[0]==216 and offsets[-1]==len(index)-4,'index')
    records=None
    for a,b,c in zip(offsets[::2],offsets[1::2],offsets[2::2]):
        if index[a:b].rstrip(b'\0')!=b'Textures':
            continue
        n,=struct.unpack_from('<I',index,b)
        need(n==7305 and c-b==4+16*n,'texture index')
        ids=struct.unpack_from(f'<{n}I',index,b+4)
        need(len(set(ids))==n,'texture IDs')
        records={k:struct.unpack_from('<III',index,b+4+4*n+12*i) for i,k in enumerate(ids)}
    need(records is not None,'texture index missing')
    required=set();at=16;count=0
    need(wire[:8]==b'HSM3WIR1' and struct.unpack_from('<II',wire,8)==(1,3662),'wire header')
    while at<len(wire):
        model,ordinal,key,n=struct.unpack_from('<4I',wire,at);at+=16
        data=wire[at:at+n];at+=n
        need(n in (40,52) and len(data)==n and zlib.crc32(data)==key,'wire identity')
        required.update(struct.unpack_from('>4I',data,16));count+=1
    need(count==3662 and len(required)==1328 and required<=records.keys(),'material texture census')
    with ExitStack() as stack:
        maps=[stack.enter_context(mmap.mmap(stack.enter_context(Path(p).open('rb')).fileno(),0,access=mmap.ACCESS_READ)) for p in parts]
        ends=[0];digest=hashlib.sha256()
        for m in maps:
            for pos in range(0,len(m),8<<20):digest.update(m[pos:pos+(8<<20)])
            ends.append(ends[-1]+len(m))
        need(ends[-1]==archive_bytes and digest.hexdigest()==arc_sha,'archive identity')
        def read(off,n):
            need(0<=off<ends[-1] and 0<n<=ends[-1]-off,'archive extent')
            out=bytearray()
            while n:
                i=bisect.bisect_right(ends,off)-1
                count=min(n,ends[i+1]-off)
                out.extend(maps[i][off-ends[i]:off-ends[i]+count])
                off+=count;n-=count
            return bytes(out)
        directory=struct.unpack('<I',read(0,4))[0]
        need(directory==archive_footer,'archive footer identity')
        result=bytearray(b'HSM3TEX1'+struct.pack('<IIQ',1,len(required),ends[-1])+digest.digest())
        for key in sorted(required):
            off,n,z=records[key];need(not z and off>=4 and off+n<=directory,'indexed extent')
            raw=read(off,n)
            need(raw[:4]==b'TXFL' and zlib.crc32(raw[4:raw.index(0,4)].upper())==key,'TXFL identity')
            p=raw.find(b'DDS ',0,512);need(p>=5 and raw.find(b'DDS ',p+4,512)<0,'DDS position')
            d=raw[p:];need(len(d)>=128,'DDS size')
            h=struct.unpack_from('<31I',d,4)
            need(h[0]==124 and h[18]==32 and h[27]==0 and h[5]<=1,'DDS header')
            fmt=h[20] if h[19]==4 else 21
            need(fmt in (0x31545844,0x35545844,113,21) and
                h[19:26] in ((4,fmt,0,0,0,0,0),(65,0,32,0xff0000,0xff00,0xff,0xff000000)),
                'DDS format')
            w,y,levels=h[3],h[2],h[6] or 1
            need(0<w<=8192 and 0<y<=8192 and 0<levels<=14,'DDS dimensions')
            width,height=w,y;size=128
            for i in range(levels):
                size+=((w+3)//4)*((y+3)//4)*(8 if fmt==0x31545844 else 16) if fmt in (0x31545844,0x35545844) else w*y*(8 if fmt==113 else 4)
                need((w,y)!=(1,1) or i+1==levels,'mip chain')
                w=max(1,w//2);y=max(1,y//2)
            need(size==len(d),'DDS mip extent')
            result+=struct.pack('<7I',key,off+p,len(d),fmt,width,height,levels)+hashlib.sha256(d).digest()
    need(sha(result)==output_sha,'catalog identity')
    return result

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--index',type=Path,required=True);p.add_argument('--wire',type=Path,required=True)
    p.add_argument('--parts',type=Path,nargs='+',required=True);p.add_argument('--out',type=Path,required=True)
    p.add_argument('--category',type=int,choices=(8,9,10,11),default=8)
    a=p.parse_args();out=a.out.resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and (root==Path('/') or (out!=root and root not in out.parents)) and
         all(out!=v.resolve() for v in (a.index,a.wire,*a.parts)),'fresh private output required')
    result=build(a.index.read_bytes(),a.wire.read_bytes(),a.parts,a.category)
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'HSM3TEX1.bin';stage.write_bytes(result);stage.rename(out)
    print('1328 native texture identities; no game activation')
