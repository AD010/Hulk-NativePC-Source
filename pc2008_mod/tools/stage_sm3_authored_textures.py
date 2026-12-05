#!/usr/bin/env python3
"""Stage the missing Xbox-origin DDS records in an independent private SM3 bank.
Use the already verified converted texture generation, including original Xbox
versions of shared PC IDs. No archive repacking or changes to Category 10.
"""
import argparse
import bisect
from collections import Counter
from contextlib import ExitStack
import hashlib
import json
import mmap
from pathlib import Path
import struct
import tempfile
import zipfile
import zlib

PINS={
    'index':'f7f6f010614cfe0c56d04f7088ddbc94c10b6ab52cf73f7940e5d676ca2841b1',
    'owners':'99173444502323092757868706980c90702d4df6cd4eb0d026616195f0f21f31',
    'report':'af9e46bf7c1abde42d0dcb504661a8064d7daa7e0527aa8d25c4c28b8b2e4876',
    'shared':'74eb162782b4eb0fbef2f938262636ed42adb9ea242f28f5a1eb106d65fe7b45',
    'existing':'dbea2c07e56e02dccc8263d2ee38bdf1f8a3ea96d8b712515a300a0c1325daa5',
    'archive':'74f457f1f6c4aed21ebd6b376ee503e841229d97dc5c127936dae75dc3fddb5c',
}
ROW=struct.Struct('<8I32s')
COUNT=5341
DIRECTORY=16+ROW.size*COUNT

def need(ok,msg):
    if not ok:raise ValueError(msg)

def sha(b):return hashlib.sha256(b).hexdigest()

def textures(index):
    need(struct.unpack_from('<I',index)[0]==52,'index header')
    offs=struct.unpack_from('<53I',index,4)
    need(offs[0]==216 and offs[-1]==len(index)-4 and all(a<b for a,b in zip(offs,offs[1:])),'index extent')
    for a,b,c in zip(offs[::2],offs[1::2],offs[2::2]):
        if index[a:b].rstrip(b'\0')!=b'Textures':continue
        n,=struct.unpack_from('<I',index,b);need(n==7305 and c-b==4+16*n,'texture index')
        keys=struct.unpack_from('<%dI'%n,index,b+4)
        need(all(a<b for a,b in zip(keys,keys[1:])),'index order')
        return dict(zip(keys,struct.iter_unpack('<3I',index[b+4+4*n:c])))
    raise ValueError('missing Textures group')

def decode(raw,key):
    need(raw.startswith(b'TXFL'),'TXFL magic')
    z=raw.find(b'\0',4,260);need(z>4 and zlib.crc32(raw[4:z].upper())==key,'TXFL identity')
    p=raw.find(b'DDS ',z+1,512);need(p>=z+6 and raw.find(b'DDS ',p+4,512)<0,'DDS position')
    d=raw[p:];need(128<=len(d)<=64<<20 and struct.unpack_from('<I',raw,p-4)[0]==len(d),'DDS extent')
    h=struct.unpack_from('<31I',d,4)
    need(h[0]==124 and h[18]==32 and h[5]<=1 and h[27] in (0,0xfe00),'DDS header')
    fmt=h[20] if h[19]==4 else 21
    need(fmt in (0x31545844,0x35545844,113,21) and h[19:26] in (
        (4,fmt,0,0,0,0,0),(65,0,32,0xff0000,0xff00,0xff,0xff000000)),'DDS format')
    w,y,levels=h[3],h[2],h[6] or 1;faces=6 if h[27] else 1
    need(0<w<=8192 and 0<y<=8192 and 0<levels<=14,'DDS dimensions')
    need(faces==1 or (w==y and levels==1 and fmt==0x35545844),'cube format')
    width,height=w,y;extent=0
    for i in range(levels):
        extent+=((w+3)//4)*((y+3)//4)*(8 if fmt==0x31545844 else 16) if fmt in (0x31545844,0x35545844) else w*y*(8 if fmt==113 else 4)
        need((w,y)!=(1,1) or i+1==levels,'mip chain')
        w=max(1,w//2);y=max(1,y//2)
    need(128+faces*extent==len(d),'DDS payload size')
    return d,fmt,width,height,levels,faces

def build(index,owners,report,shared,existing,parts,out):
    files=[Path(p).resolve() for p in (index,owners,report,shared,existing,*parts)]
    out=Path(out).resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and out!=root and root not in out.parents and all(p!=out and p not in out.parents and out not in p.parents for p in files),'private fresh output required')
    index,owners,report,shared,existing,*parts=files
    ib,ob,rb,cb=[p.read_bytes() for p in (index,owners,report,existing)]
    need(all(sha(b)==PINS[k] for k,b in zip(('index','owners','report','existing'),(ib,ob,rb,cb))),'source table identity')
    with shared.open('rb') as f:need(hashlib.file_digest(f,'sha256').hexdigest()==PINS['shared'],'shared source identity')
    old={v[0] for v in struct.iter_unpack('<7I32s',cb[56:])};need(len(old)==1328,'old catalog')
    own={int(x['id'],16):x for x in json.loads(ob)['records']};need(len(own)==7305,'owner count')
    overrides={x['id']:x for x in json.loads(rb)['records']};need(len(overrides)==729,'shared count')
    source=set(overrides)|{k for k,v in own.items() if v['source']=='xbox_usa'}
    need(len(source)==6669 and old<=source and len(source-old)==COUNT,'source IDs')
    rows=textures(ib);need(rows.keys()==own.keys(),'owner/index mismatch')
    out.parent.mkdir(parents=True,exist_ok=True)
    with ExitStack() as stack,tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        maps=[stack.enter_context(mmap.mmap(stack.enter_context(p.open('rb')).fileno(),0,access=mmap.ACCESS_READ)) for p in parts]
        ends=[0];digest=hashlib.sha256()
        for m in maps:
            for i in range(0,len(m),8<<20):digest.update(m[i:i+(8<<20)])
            ends.append(ends[-1]+len(m))
        need(ends[-1]==1452233408 and digest.hexdigest()==PINS['archive'],'archive identity')
        def read(o,n):
            need(4<=o and 0<n<=0x568a78ae-o,'record extent')
            buf=bytearray()
            while n:
                i=bisect.bisect_right(ends,o)-1;c=min(n,ends[i+1]-o)
                buf.extend(maps[i][o-ends[i]:o-ends[i]+c]);o+=c;n-=c
            return bytes(buf)
        z=stack.enter_context(zipfile.ZipFile(shared));need(set(z.namelist())=={f'{k:08x}.txfl' for k in overrides},'shared entries')
        stage=Path(tmp)/'candidate';stage.mkdir();path=stage/'HSM3TEX2.bin'
        directory=bytearray(struct.pack('<8sII',b'HSM3TEX2',2,COUNT));counts=Counter()
        with path.open('w+b') as f:
            f.write(bytes(DIRECTORY))
            for k in sorted(source-old):
                if k in overrides:
                    raw=z.read(f'{k:08x}.txfl');pin=overrides[k]['xbox_sha256']
                else:
                    o,n,reserved=rows[k];need(not reserved and own[k]['source']=='xbox_usa','source owner')
                    raw=read(o,n);pin=own[k]['native_sha256']
                need(sha(raw)==pin,'source record identity')
                d,fmt,w,h,levels,faces=decode(raw,k)
                directory.extend(ROW.pack(k,f.tell(),len(d),fmt,w,h,levels,faces,hashlib.sha256(d).digest()))
                f.write(d);counts[faces]+=1
            need(len(directory)==DIRECTORY and counts=={1:5330,6:11},'texture corpus')
            size=f.tell();f.seek(0);f.write(directory)
        with path.open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as m:
            end=DIRECTORY
            for k,o,n,fmt,w,h,l,faces,pin in ROW.iter_unpack(directory[16:]):
                need(o==end and hashlib.sha256(m[o:o+n]).digest()==pin,'bank readback');end+=n
            need(end==len(m)==size,'bank extent');banksha=sha(m)
        info=dict(format='HulkPC-authored-texture-bank-v2',source_pins=PINS,existing=1328,additional_2d=counts[1],additional_cubes=counts[6],total_source=6669,bank_bytes=size,directory_sha256=sha(directory),bank_sha256=banksha,game_verified=False,installation_approved=False)
        (stage/'report.json').write_text(json.dumps(info,indent=2)+'\n');stage.rename(out)
    return info

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('index','owners','report','shared','existing','out'):p.add_argument('--'+n,type=Path,required=True)
    p.add_argument('--parts',type=Path,nargs='+',required=True)
    print(json.dumps(build(**vars(p.parse_args())),indent=2))
