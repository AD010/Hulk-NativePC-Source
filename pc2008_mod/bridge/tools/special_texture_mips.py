"""Decode authenticated Hulk 2D uncompressed GPU layouts to legacy D3D9 DDS.
RGBA8 uses the original Z,Y,X,W fetch swizzle, EXPAND preserves half words,
and unsigned k_8 replicates its single value into all four sampled lanes.
No runtime material compatibility claim. Packed coordinates and tile address
follow the Xenos layout documented by Xenia (BSD-3-Clause).
"""
import struct,math
import xbox_texture_to_dds as x

FORMATS={2:(1,0xd10),6:(4,0xc14),29:(8,0xd11)}


def descriptor(raw):
    d=struct.unpack('>13I',raw[-52:]);fmt=d[8]
    x.require(d[:7]==(3,1,0,0,0,0xffff0000,0xffff0000) and fmt in FORMATS and d[9]>>26==0 and d[10]==FORMATS[fmt][1],'special descriptor')
    x.require(d[7]&0x80000000 and d[7]&1023==(0x156 if fmt==29 else 2) and d[12]&4095==0xa00,'special fetch')
    return d,fmt,(d[9]&8191)+1,((d[9]>>13)&8191)+1


def storage(w,h,b):
    x.require(0<w<=8192 and 0<h<=8192,'special dimensions')
    pitch=(w+31)&~31;rows=(h+31)&~31
    return pitch,rows,pitch*rows*b


def linear(raw,w,h,b,pitch,rows,px=0,py=0):
    x.require(len(raw)==pitch*rows*b and px+w<=pitch and py+h<=rows,'special allocation extent')
    out=bytearray(w*h*b);seen=set();log=b.bit_length()-1
    for y in range(h):
        sy=y+py
        for xx in range(w):
            sx=xx+px;v=(((((sy>>5)*(pitch>>5)+(sx>>5))<<6)|(((sy>>1)&7)<<3)|(sx&7))<<log)
            bank=(sy>>4)&1;pipe=((sx>>3)&3)^(((sy>>3)&1)<<1)
            addr=((sy&1)<<4)|(pipe<<6)|(bank<<11)|(v&15)|(((v>>4)&1)<<5)|(((v>>5)&7)<<8)|((v>>8)<<12)
            x.require(addr+b<=len(raw) and addr%b==0 and addr not in seen,'special tile extent or alias');seen.add(addr)
            at=(y*w+xx)*b;out[at:at+b]=raw[addr:addr+b]
    return bytes(out),seen


def decode(raw,key,stream=None,stream_key=None):
    need=x.require
    need(raw[:4]==b'LFXT' and 100<=len(raw)<=x.LIMIT,'special envelope')
    z=raw.find(b'\0',4,133);name=raw[4:z];a=z+1
    need(z>4 and x.resource_hash(name)==key and all(33<=v<=126 and v not in (47,92) for v in name),'special owner')
    d,fmt,rw,rh=descriptor(raw);b=FORMATS[fmt][0];n=x.u32(raw,a+13);need(raw[a] in (0,1) and n in (1,2),'special resident count')
    need(x.u32(raw,a+1)==rw and x.u32(raw,a+5)==rh,'special resident dimensions');x.metric(raw,a+9,rw,rh)
    pitch,rows,size=storage(rw,rh,b)
    need(((d[7]>>22)&511)*32==pitch and d[12]>>12==0 and d[11]==(n-1)<<6,'special resident fetch range')
    need(x.u32(raw,a+17)==size,'special resident allocation size')
    levels=[];w,h=rw,rh
    if stream is not None:
        need(n==1 and fmt in (6,29) and stream_key==x.resource_hash(name+b'_STREAM') and x.u32(raw,a+22)==stream_key,'special stream owner')
        need(raw[a+21]==1 and x.u32(raw,a+26)==0x01000000,'special stream header')
        count=raw[a+30];need(count==2,'special stream mip count');outer=a+31+8*count
        sd,sf,w,h=descriptor(stream)
        need(sf==fmt and w==rw<<count and h==rh<<count and x.u32(stream,0)==len(stream)-4,'special stream identity')
        need(sd[11]==64 and ((sd[7]>>22)&511)*32==storage(w,h,b)[0] and (sd[12]>>12)*4096==storage(w,h,b)[2],'special stream fetch range')
        cursor=4
        for i in range(count):
            mw,mh=w>>i,h>>i;p,r,s=storage(mw,mh,b)
            need(x.u32(raw,a+31+i*8)==s and cursor+s<=len(stream)-52,'special stream mip extent');x.metric(raw,a+35+i*8,mw,mh)
            pixels,_=linear(memoryview(stream)[cursor:cursor+s],mw,mh,b,p,r);levels.append(pixels);cursor+=s
        need(cursor==len(stream)-52,'special stream trailing bytes')
    else:
        outer=a+18+4*n;need(raw[outer-1]==0,'special standalone flag')
        if n==2:
            need(fmt in (6,29) and (rw,rh)==(8,8) and struct.unpack_from('>i',raw,a+21)[0]==-4*b,'special tiny packed descriptor')
        else:need(fmt!=29 and (fmt!=2 or (rw,rh)==(256,256)),'special standalone format')
    need(outer+8+size+52==len(raw) and x.u32(raw,outer)==len(raw)-outer-4 and x.u32(raw,outer+4)==len(raw)-outer-8,'special resident data section')
    resident=memoryview(raw)[outer+8:-52]
    if n==1:
        pixels,_=linear(resident,rw,rh,b,pitch,rows);levels.append(pixels)
    else:
        seen=set()
        for i in range(n):
            pixels,used=linear(resident,rw>>i,rh>>i,b,pitch,rows,16>>i,0)
            need(not seen&used,'special packed mip alias');seen.update(used);levels.append(pixels)
    if fmt==2:
        levels=[b''.join(bytes([v])*4 for v in p) for p in levels]
    if fmt==29:
        # Source descriptor is EXPAND (half float), not UNORM or signed integer.
        # Preserve all half-word bits, including sign, without quantization.
        pixel_format=[32,4,113,0,0,0,0,0];bpp=8
    else:
        pixel_format=[32,65,0,32,0xff0000,0xff00,0xff,0xff000000];bpp=4
    sizes=[max(1,w>>i)*max(1,h>>i)*bpp for i in range(len(levels))]
    need([len(p) for p in levels]==sizes,'special linear mip extent')
    flags=0x100f|(0x20000 if len(levels)>1 else 0);caps=0x1000|(0x400008 if len(levels)>1 else 0)
    dds=b'DDS '+struct.pack('<31I',*([124,flags,h,w,w*bpp,0,len(levels)]+[0]*11+pixel_format+[caps,0,0,0,0]))+b''.join(levels)
    txfl=b'TXFL'+name+b'\0'+struct.pack('<B2IfI',raw[a],w,h,math.sqrt(w*h),len(levels))+struct.pack('<%dI'%len(sizes),*sizes)+struct.pack('<BI',0,len(dds))+dds
    return name,fmt,txfl
