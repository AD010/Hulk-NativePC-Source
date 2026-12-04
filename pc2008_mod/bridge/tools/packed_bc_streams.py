"""Decode streamed BC chains with a packed resident mip tail.

The original stream stores its high levels in independent tiled allocations.
The LFXT resident record stores the last levels in packed allocations. Never
interpret the number of allocations as the number of authored mip levels.
Resident-only mode is a lower-resolution preview, NOT a full texture.
"""
import struct

import xbox_texture_to_dds as x
import packed_bc_mips as packed


def decode(raw,key,stream=None,stream_key=None,*,resident_only=False):
    need=x.require
    need((stream is not None)!=resident_only,'select full stream or explicit resident preview')
    need(100<=len(raw)<=x.LIMIT and raw[:4]==b'LFXT','packed stream envelope')
    z=raw.find(b'\0',4,133);name=raw[4:z];a=z+1
    need(z>4 and x.resource_hash(name)==key and all(33<=v<=126 and v not in (47,92) for v in name),'packed stream owner')
    need(stream_key==x.resource_hash(name+b'_STREAM'),'packed stream resource identity')
    d=struct.unpack('>13I',raw[-52:]);fmt,rw,rh=x.descriptor(raw);b=8 if fmt==18 else 16
    n=x.u32(raw,a+13);flag=a+17+4*n
    need(2<=n<=14 and n==(d[11]>>6)+1 and flag+10<=len(raw)-60,'packed resident mip count')
    need(raw[flag]==1 and x.u32(raw,flag+1)==stream_key and x.u32(raw,flag+5)==0,'packed stream link')
    count=raw[flag+9];outer=flag+10+8*count
    need(1<=count<=13 and outer+60<=len(raw) and count+n<=14,'packed stream table extent')
    need(x.u32(raw,outer)==len(raw)-outer-4 and x.u32(raw,outer+4)==len(raw)-outer-8,'packed stream data extent')
    # Construct only the equivalent standalone envelope. The authentic
    # resident GPU descriptor and ALL tiled allocations are unchanged.
    resident_raw=raw[:flag]+b'\0'+raw[outer:]
    rn,resident=packed.decode(resident_raw,key)
    need(rn==name,'packed resident owner')
    header=struct.unpack_from('<31I',resident,4)
    need(header[2:4]==(rh,rw) and header[6]==n,'packed resident DDS dimensions/count')
    w,h=rw<<count,rh<<count
    need(w<=8192 and h<=8192 and count+n<=max(w,h).bit_length(),'packed full chain dimensions')
    cursor=4;levels=[]
    if stream is not None:
        need(56<=len(stream)<=x.LIMIT and x.u32(stream,0)==len(stream)-4 and x.descriptor(stream)==(fmt,w,h),'packed stream descriptor')
        sd=struct.unpack('>13I',stream[-52:]);base=x.storage(w,h,b)[3]
        need(sd[7]&1023==d[7]&1023 and sd[7]>>31==1 and ((sd[7]>>22)&511)*32==x.storage(w,h,b)[2]*4 and
             sd[11]==(count-1)<<6 and sd[12]==((base//4096 if count>1 else 0)<<12)|0xa00,'packed stream fetch layout')
    for i in range(count):
        mw,mh=w>>i,h>>i;size=x.storage(mw,mh,b)[3];at=flag+10+8*i
        need(x.u32(raw,at)==size and size%4096==0 and cursor+size<=x.LIMIT,'packed stream mip extent')
        x.metric(raw,at+4,mw,mh)
        if stream is not None:
            need(cursor+size<=len(stream)-52,'packed stream truncated mip')
            levels.append(x.untile(memoryview(stream)[cursor:cursor+size],mw,mh,b))
        cursor+=size
    if resident_only:return name,resident
    need(cursor==len(stream)-52,'packed stream unconsumed allocation')
    at=128
    for i in range(n):
        mw,mh=max(1,rw>>i),max(1,rh>>i);size=((mw+3)//4)*((mh+3)//4)*b
        need(at+size<=len(resident),'packed resident mip extent');levels.append(resident[at:at+size]);at+=size
    need(at==len(resident) and len(levels)==count+n,'packed complete chain extent')
    return name,x.make_dds(w,h,fmt,levels)
