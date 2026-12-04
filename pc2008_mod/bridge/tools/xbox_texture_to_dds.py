#!/usr/bin/env python3
"""Convert original Hulk Xbox LFXT/TexStreams BC1/BC2/BC3 to legacy D3D9 DDS.
Read-only input; no Xbox runtime, no game asset published. Cache offline.
The DDS is a host texture, NOT an EoR PC ARC record or automatic material mapping.
Layout adapted from this repository's original texture GPU layout/stream/mip
decoders (native_port/src/eor_original_texture_*.cpp, eor_xenos_texture_mips.cpp);
Xenos tile equation follows Xenia's BSD-licensed gpu/texture_address.h.
"""
import argparse
import hashlib
import math
import os
import struct
import zlib
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from eor_ind_endian_bridge import convert

INDEX_HASHES = {
    "usa": "ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d",
    "older": "46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820",
}
LIMIT = 64 << 20

def require(ok, msg):
    if not ok:
        raise ValueError(msg)

def u32(data, offset):
    require(0 <= offset <= len(data)-4, "truncated BE field")
    return struct.unpack_from(">I", data, offset)[0]

def metric(data, offset, w, h):
    f = struct.unpack_from(">f", data, offset)[0]
    expected = math.sqrt(w*h)
    require(math.isfinite(f) and abs(f-expected) <= max(.01, expected*2e-5),
            "invalid source mip metric")

def resource_hash(name):
    return zlib.crc32(name.upper()) & 0xffffffff

def read_index(path, region):
    raw = path.read_bytes()
    require(hashlib.sha256(raw).hexdigest() == INDEX_HASHES[region],
            "Xbox index SHA-256 does not match selected region")
    convert(raw, ">", "<")  # strict original EoR metadata validation
    n = u32(raw, 0)
    offsets = struct.unpack_from(">" + "I"*(n+1), raw, 4)
    groups = {}
    for i in range(0,n,2):
        a,b,c = offsets[i:i+3]
        name = raw[a:b].split(b"\0",1)[0].decode("ascii")
        count = u32(raw,b)
        groups[name] = {u32(raw,b+4+4*j):
                        struct.unpack_from(">III",raw,b+4+4*count+12*j)
                        for j in range(count)}
    return groups

class ArchiveReader:
    """One read-only descriptor, validated against the complete source index.

    All extent checks run once, not once per resource. The caller must close
    the reader (prefer a context manager). A failed read is fatal to a batch,
    never a reason to silently omit an owner from a DDS identity map.
    """
    def __init__(self,path,entries):
        self.path=Path(path)
        self.entries=dict(entries)
        previous=4
        for offset,size,reserved in sorted(self.entries.values()):
            require(not reserved and size>0 and offset>=previous,
                    "overlapping or invalid source ARC extent")
            previous=offset+size
        self.end=previous
        self.file=None

    def __enter__(self):
        if self.file is not None:
            raise RuntimeError("ARC reader already open")
        f=self.path.open("rb")
        try:
            prefix=f.read(4)
            require(len(prefix)==4 and int.from_bytes(prefix,"little")==self.end
                    and self.end<=os.fstat(f.fileno()).st_size,
                    "ARC and selected index do not match")
        except BaseException:
            f.close()
            raise
        self.file=f
        return self

    def __exit__(self,*exc):
        if self.file is not None:
            self.file.close()
            self.file=None

    def keys_in_file_order(self):
        return sorted(self.entries,key=lambda key:self.entries[key][0])

    def read(self,key):
        if self.file is None:
            raise RuntimeError("ARC reader is not open")
        require(key in self.entries,"resource absent from selected index")
        offset,size,_=self.entries[key]
        require(0<size<=LIMIT,"source record exceeds decoder bound")
        self.file.seek(offset)
        raw=self.file.read(size)
        if len(raw)!=size:
            raise OSError("truncated source ARC record")
        return raw

def read_record(path, entries, key):
    with ArchiveReader(path,entries) as archive:
        return archive.read(key)

def descriptor(raw):
    require(len(raw)>=52, "missing GPU descriptor")
    d = struct.unpack(">13I",raw[-52:])
    require(d[:7]==(3,1,0,0,0,0xffff0000,0xffff0000)
            and d[8] in (0x12,0x13,0x14) and d[10]==0xd10
            and d[9]>>26==0, "unsupported GPU descriptor (only 2D BC1/BC2/BC3)")
    return d[8], (d[9]&8191)+1, ((d[9]>>13)&8191)+1

def storage(w,h,bpb):
    require(0<w<=8192 and 0<h<=8192, "invalid mip extent")
    bx,by = (w+3)//4,(h+3)//4
    pitch,rows = (bx+31)&~31,(by+31)&~31
    return bx,by,pitch,pitch*rows*bpb

def tiled_offset(x,y,pitch,bpb):
    # Coordinates in BC blocks, not pixels. Source BC blocks use no byte swap.
    v = (((((y>>5)*(pitch>>5)+(x>>5))<<6) |
          (((y>>1)&7)<<3) | (x&7)) << (3 if bpb==8 else 4))
    bank = (y>>4)&1
    pipe = ((x>>3)&3)^(((y>>3)&1)<<1)
    return ((y&1)<<4)|(pipe<<6)|(bank<<11)|(v&15)|(((v>>4)&1)<<5)|(((v>>5)&7)<<8)|((v>>8)<<12)

def untile(raw,w,h,bpb):
    bx,by,pitch,size = storage(w,h,bpb)
    require(len(raw)==size, "mip allocation length mismatch")
    out = bytearray(bx*by*bpb)
    for y in range(by):
        for x in range(bx):
            src = tiled_offset(x,y,pitch,bpb)
            dst = (y*bx+x)*bpb
            require(src+bpb<=size,"tile outside mip")
            out[dst:dst+bpb]=raw[src:src+bpb]
    return bytes(out)

def decode(lfxt,key,stream=None,stream_key=None,*,resident_only=False):
    require(not (stream is not None and resident_only),'conflicting stream modes')
    require(60<=len(lfxt)<=LIMIT and lfxt[:4]==b"LFXT","not an LFXT record")
    end = lfxt.find(b"\0",4,133)
    name = lfxt[4:end] if end>4 else b""
    require(name and all(33<=c<=126 and c not in (47,92) for c in name)
            and resource_hash(name)==key,"LFXT name/hash mismatch")
    base=end+1
    candidates=[at for at in range(base,min(len(lfxt)-8,base+128)+1)
                if u32(lfxt,at)==len(lfxt)-at-4
                and u32(lfxt,at+4)==len(lfxt)-at-8
                and len(lfxt)-at-8>=52]
    require(len(candidates)==1,"ambiguous/missing LFXT data section")
    outer=candidates[0]
    fmt,rw,rh=descriptor(lfxt)
    require((u32(lfxt,base+1)&65535)==rw and (u32(lfxt,base+5)&65535)==rh,
            "resident dimension mismatch")
    bpb=8 if fmt==0x12 else 16
    resident=memoryview(lfxt)[outer+8:-52]
    layouts=[]
    if stream is not None or resident_only:
        require(stream_key==resource_hash(name+b"_STREAM"),"stream owner mismatch")
        hits=[base+i for i in (34,22) if base+i+4<=outer and u32(lfxt,base+i)==stream_key]
        require(len(hits)==1,"missing/ambiguous LFXT stream link")
        at=hits[0]+8
        require(at<outer,"missing stream mip count")
        count=lfxt[at]
        require(1<=count<=13 and at+1+8*count==outer,"invalid stream table")
        w,h=rw*(1<<count),rh*(1<<count)
        require(w<=8192 and h<=8192,"stream dimensions exceed codec bounds")
        if stream is not None:
            require(56<=len(stream)<=LIMIT and u32(stream,0)==len(stream)-4,"stream envelope")
            require(descriptor(stream)==(fmt,w,h),"stream descriptor mismatch")
        metric(lfxt,base+9,rw,rh)
        cursor=4
        for i in range(count):
            at2=at+1+8*i
            mw,mh=w>>i,h>>i
            size=storage(mw,mh,bpb)[3]
            require(u32(lfxt,at2)==size and size%4096==0 and cursor+size<=LIMIT,
                    "stream mip size mismatch")
            metric(lfxt,at2+4,mw,mh)
            if stream is not None:
                require(cursor+size<=len(stream)-52,"truncated stream mip")
                layouts.append((mw,mh,memoryview(stream)[cursor:cursor+size]))
            cursor+=size
        if stream is not None:
            require(cursor==len(stream)-52,"unconsumed stream bytes")
    else:
        require(outer==base+22 and lfxt[base+21]==0 and u32(lfxt,base+13)==1
                and u32(lfxt,base+17)==len(resident),"unsupported standalone LFXT")
        word=u32(lfxt,len(lfxt)-52+28)
        require(word&3==2 and word>>31 and u32(lfxt,len(lfxt)-8)==0
                and u32(lfxt,len(lfxt)-4)==0xa00
                and ((word>>22)&511)*32==storage(rw,rh,bpb)[2]*4
                and len(resident)==storage(rw,rh,bpb)[3],"unsupported standalone allocation")
    cursor=0
    w,h=rw,rh
    while cursor<len(resident):
        size=storage(w,h,bpb)[3]
        require(cursor+size<=len(resident) and len(layouts)<14,"invalid resident mip range")
        layouts.append((w,h,resident[cursor:cursor+size]))
        cursor+=size
        if w==1 and h==1:
            break
        w,h=max(1,w>>1),max(1,h>>1)
    require(cursor==len(resident) and layouts,"unconsumed resident bytes")
    w,h=layouts[0][:2]
    require(len(layouts)<=max(w,h).bit_length(),"too many mips")
    for i,(mw,mh,_) in enumerate(layouts):
        require((mw,mh)==(max(1,w>>i),max(1,h>>i)),"inconsistent mip dimensions")
    mips=[untile(data,mw,mh,bpb) for mw,mh,data in layouts]
    return name,make_dds(w,h,fmt,mips)

def decode_complete(raw,key,stream=None,stream_key=None,*,resident_only=False):
    """Select the authored layout, never fall back after a packed decode fails.

    Keep decode() for byte-identical reproduction of older pinned generations.
    New interactive conversions use this entry point.
    """
    require(not (stream is not None and resident_only),'conflicting stream modes')
    require(100<=len(raw)<=LIMIT and raw[:4]==b'LFXT','BC texture envelope')
    fmt,w,h=descriptor(raw)
    d=struct.unpack('>13I',raw[-52:])
    if d[11]:
        if stream is not None or resident_only:
            from packed_bc_streams import decode as packed_stream
            return packed_stream(raw,key,stream,stream_key,resident_only=resident_only)
        require(stream_key is None,'missing source stream')
        from packed_bc_mips import decode as packed_standalone
        return packed_standalone(raw,key)
    require(stream_key is None or stream is not None or resident_only,'missing source stream')
    return decode(raw,key,stream,stream_key,resident_only=resident_only)


def make_dds(w,h,fmt,mips):
    count=len(mips)
    require(fmt in (0x12,0x13,0x14),"unsupported BC format")
    fourcc=int.from_bytes({0x12:b"DXT1",0x13:b"DXT3",0x14:b"DXT5"}[fmt],"little")
    flags=0x81007 | (0x20000 if count>1 else 0)
    caps=0x1000 | (0x400008 if count>1 else 0)
    header=[124,flags,h,w,len(mips[0]),0,count]+[0]*11
    header += [32,4,fourcc,0,0,0,0,0]+[caps,0,0,0,0]
    return b"DDS "+struct.pack("<31I",*header)+b"".join(mips)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--index",type=Path,required=True)
    p.add_argument("--region",choices=INDEX_HASHES,required=True)
    p.add_argument("--textures",type=Path,required=True)
    p.add_argument("--texstreams",type=Path)
    p.add_argument("--resident-only",action="store_true",help="allow verified resident mip chain when the stream ARC is unavailable")
    p.add_argument("--hash",type=lambda x:int(x,0),required=True)
    p.add_argument("--output",type=Path,required=True)
    a=p.parse_args()
    groups=read_index(a.index,a.region)
    raw=read_record(a.textures,groups["Textures"],a.hash)
    end=raw.find(b"\0",4,133)
    require(end>4,"missing resource name")
    sk=resource_hash(raw[4:end]+b"_STREAM")
    stream=None
    resident_only=False
    if sk in groups.get("TexStreams",{}):
        if a.texstreams is not None:
            stream=read_record(a.texstreams,groups["TexStreams"],sk)
        else:
            require(a.resident_only,"matching TexStreams archive required")
            resident_only=True
    name,dds=decode_complete(raw,a.hash,stream,sk if stream is not None or resident_only else None,resident_only=resident_only)
    require(a.output.suffix.lower()==".dds","output must be DDS")
    with a.output.open("xb") as f:
        f.write(dds)
    print(name.decode("ascii"),len(dds),"bytes",hashlib.sha256(dds).hexdigest())

if __name__=="__main__":
    main()
