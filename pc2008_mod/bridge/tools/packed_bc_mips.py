"""Native BC mip-tail extraction from original Hulk LFXT.
Packed coordinates follow Xenia texture_util.cc GetPackedMipOffset (BSD-3-Clause).
This module handles only the authenticated standalone 2D BC layout.
"""
import struct
import xbox_texture_to_dds as x


def decode(raw,key):
    need=x.require
    need(100<=len(raw)<=x.LIMIT and raw[:4]==b'LFXT','packed BC envelope')
    z=raw.find(b'\0',4,133);name=raw[4:z];a=z+1
    need(z>4 and x.resource_hash(name)==key and all(33<=c<=126 and c not in (47,92) for c in name),'packed BC name')
    d=struct.unpack('>13I',raw[-52:]);fmt,w,h=x.descriptor(raw);b=8 if fmt==18 else 16
    maxlevel=(d[11]>>6)&15;n=x.u32(raw,a+13);outer=a+18+4*n
    need(raw[a] in (0,1) and 1<=maxlevel<max(w,h).bit_length() and n==maxlevel+1 and outer+60<=len(raw),'packed BC mip count')
    need(d[11]==maxlevel<<6 and d[12]&4095==0xa00 and d[7]&3==2 and d[7]>>31,'packed BC fetch')
    need(x.u32(raw,a+1)==w and x.u32(raw,a+5)==h,'packed BC dimensions');x.metric(raw,a+9,w,h)
    need(raw[outer-1]==0 and x.u32(raw,outer)==len(raw)-outer-4 and x.u32(raw,outer+4)==len(raw)-outer-8,'packed BC extent')
    res=memoryview(raw)[outer+8:-52];lw,lh=(w-1).bit_length(),(h-1).bit_length();tail=max(0,min(lw,lh)-4)
    _,_,basepitch,basesize=x.storage(w,h,b)
    need((d[12]>>12)*4096==(basesize if tail else 0) and ((d[7]>>22)&511)*32==basepitch*4,'packed BC base/mip address')
    cur=0;alloc={};mips=[];used=set()
    for i in range(n):
        level=min(i,tail);mw,mh=max(1,w>>i),max(1,h>>i)
        if level not in alloc:
            pw,ph=(w,h) if level==0 else (max(1,(1<<lw)>>level),max(1,(1<<lh)>>level))
            _,_,pitch,size=x.storage(pw,ph,b);alloc[level]=(cur,pitch,size);cur+=size
        off,pitch,size=alloc[level];px=py=0
        if i>=tail:
            j=i-tail
            if j<3:
                if lw>lh:py=(16>>j)//4
                else:px=(16>>j)//4
            else:
                v=(1<<(max(lw,lh)-tail))>>(j-2)
                if lw>lh:px=v//4
                else:py=v//4
        need(cur<=len(res),'packed BC allocation extent')
        bx,by=(mw+3)//4,(mh+3)//4
        # Use the same source tile equation as the proven ordinary BC path.
        dst=bytearray(bx*by*b)
        for y in range(by):
            for xx in range(bx):
                addr=x.tiled_offset(xx+px,y+py,pitch,b)
                need(xx+px<pitch and addr+b<=size,'packed BC block extent')
                src=off+addr
                # Only packed levels share allocation. Avoid tracking millions
                # of unrelated blocks of larger independent mips.
                if i>=tail:
                    need(src not in used,'packed BC mip alias');used.add(src)
                at=(y*bx+xx)*b;dst[at:at+b]=res[src:src+b]
        mips.append(bytes(dst))
    need(cur==len(res),'packed BC unconsumed allocation')
    return name,x.make_dds(w,h,fmt,mips)
