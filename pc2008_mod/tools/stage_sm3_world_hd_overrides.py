#!/usr/bin/env python3
"""Stage exact, previously converted Xbox DDS variants for original world materials."""
import argparse
import hashlib
from pathlib import Path
import struct
import zipfile
import zlib

BASE_SHA = "dbea2c07e56e02dccc8263d2ee38bdf1f8a3ea96d8b712515a300a0c1325daa5"
SOURCE_SHA = "74eb162782b4eb0fbef2f938262636ed42adb9ea242f28f5a1eb106d65fe7b45"
FINAL_SHA = "07001e36f8b32c1f5497bea38318126d3511661edb48960d02b6cacf06bf8e44"

def need(ok, msg):
    if not ok:
        raise ValueError(msg)

def sha(b):
    return hashlib.sha256(b).hexdigest()

def build(base, source):
    need(sha(base)==BASE_SHA and sha(source.read_bytes())==SOURCE_SHA, "source identity")
    need(len(base)==79736 and base[:8]==b"HSM3TEX1", "catalog identity")
    records={}
    for at in range(56,len(base),60):
        r=struct.unpack_from("<7I",base,at)
        records[r[0]]=(r,base[at+28:at+60])
    rows=[];shared=0
    with zipfile.ZipFile(source) as z:
        names=set(z.namelist())
        need(len(names)==len(z.infolist())==729,"source member count")
        for key,(r,digest) in sorted(records.items()):
            name=f"{key:08x}.txfl"
            if name not in names:
                continue
            shared+=1
            raw=z.read(name)
            need(raw[:4]==b"TXFL" and zlib.crc32(raw[4:raw.index(0,4)].upper())==key,"resource identity")
            pos=raw.find(b"DDS ",0,512)
            need(pos>=4 and len(raw)-pos>=128,"DDS extent")
            d=raw[pos:];h=struct.unpack_from("<31I",d,4)
            if hashlib.sha256(d).digest()==digest:
                continue
            fmt=h[20] if h[19]==4 else 21
            need(h[0]==124 and h[18]==32 and not h[27] and h[5]<=1 and
                 fmt in (0x31545844,0x35545844,21) and
                 h[19:26] in ((4,fmt,0,0,0,0,0),(65,0,32,0xff0000,0xff00,0xff,0xff000000)),"DDS format")
            w,y,l=h[3],h[2],h[6] or 1
            need(r[4]<=w<=8192 and r[5]<=y<=8192 and 1<=l<=14,"source dimensions")
            size=128;ww,hh=w,y
            for i in range(l):
                size+=ww*hh*4 if fmt==21 else ((ww+3)//4)*((hh+3)//4)*(8 if fmt==0x31545844 else 16)
                need((ww,hh)!=(1,1) or i+1==l,"mip extent")
                ww=max(1,ww//2);hh=max(1,hh//2)
            need(size==len(d),"DDS length")
            rows.append((key,fmt,w,y,l,d))
    need(shared==69 and len(rows)==53,"shared coverage")
    result=bytearray(b"HSM3HDX1"+struct.pack("<II",1,len(rows)))
    off=16+60*len(rows)
    for k,f,w,h,l,d in rows:
        result+=struct.pack("<7I",k,off,len(d),f,w,h,l)+hashlib.sha256(d).digest()
        off+=len(d)
    for *_,d in rows:
        result+=d
    need(sha(result)==FINAL_SHA,"final identity")
    return result

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for n in ("catalog","source","out"):
        p.add_argument("--"+n,type=Path,required=True)
    a=p.parse_args()
    root=next((p for p in Path(__file__).resolve().parents if (p/".git").exists()),None)
    out=a.out.resolve()
    need(not out.exists() and (root is None or (root!=out and root not in out.parents)) and
         all(out!=x.resolve() for x in (a.catalog,a.source)),"fresh private output required")
    result=build(a.catalog.read_bytes(),a.source)
    out.parent.mkdir(parents=True,exist_ok=True)
    with out.open("xb") as f:f.write(result)
    print("53 exact Xbox DDS overrides; no original archive changed")
