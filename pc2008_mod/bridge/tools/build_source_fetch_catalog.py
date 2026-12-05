#!/usr/bin/env python3
"""Recover per-pass Xenos texture-fetch filter requirements from original containers.
Independent of translated HLSL. Private output only. Instruction encodings:
https://github.com/xenia-project/xenia/blob/master/src/xenia/gpu/ucode.h
"""
import argparse
import hashlib
import struct
import zlib
from pathlib import Path

PINS = ('ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
        'c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd',
        'd33534af3c22f7b5bf1e7ccf3484570725ff6ff8fca00986d87ce9c70fb00c92')

def need(ok, msg):
    if not ok: raise ValueError(msg)


def decode(container, stage):
    need(len(container) >= 36, 'container extent')
    flags, virtual, physical, _, ct, _, sh, zero1, zero2 = struct.unpack_from('>9I', container)
    need(flags == (0x102a1101 if stage == 1 else 0x102a1100) and not zero1 and not zero2 and
         virtual + physical == len(container) and 36 <= sh <= virtual-8 and 36 <= ct <= virtual-32, 'container header')
    offset, size = struct.unpack_from('>2I', container, sh)
    need(size and size % 12 == 0 and offset <= physical and size <= physical-offset, 'microcode extent')
    words = list(struct.iter_unpack('>3I', container[virtual+offset:virtual+offset+size]))
    bound = len(words); at = 0; scheduled = {}; ended = False
    # The earliest nonempty execution address bounds the packed CF pairs.
    # Scan all clauses (including conditional ones), not just the first END.
    while at < bound:
        x,y,z = words[at]
        for w,t in ((x,y&65535), (((y>>16)|(z<<16))&0xffffffff,z>>16)):
            op=t>>12
            ended |= op in (2,4,6,14)
            if op not in (1,2,3,4,5,6,13,14): continue
            addr=w&4095; count=(w>>12)&7; sequence=(w>>16)&4095
            need(count<=6, 'clause count')
            if count:
                need(at<addr and addr+count<=len(words), 'clause extent')
                bound=min(bound,addr)
            for j in range(count):
                ix=addr+j; kind=(sequence>>(2*j))&1
                need(ix not in scheduled or scheduled[ix]==kind, 'conflicting clause')
                scheduled[ix]=kind
        at+=1
    need(ended and all(ix>=bound for ix in scheduled), 'control flow extent')
    count, rel=struct.unpack_from('>II',container,ct+16)
    need(count<=1024 and ct+4+rel+20*count<=virtual, 'reflection extent')
    reflected=set()
    for j in range(count):
        _,rs,reg,n,_,_,_=struct.unpack_from('>IHHHHII',container,ct+4+rel+j*20)
        if rs==3:
            need(n and reg+n<=32 and not reflected.intersection(range(reg,reg+n)), 'sampler declaration')
            reflected.update(range(reg,reg+n))
    inherit=point=complex_mask=0; samples=other=0; special=0; actual=set(); vertex_fetch=0
    for ix,kind in sorted(scheduled.items()):
        if not kind: continue
        x,y,z=words[ix]; op=x&31
        if op==0:
            need(stage==1,'pixel vertex fetch'); vertex_fetch+=1; continue
        if op!=1:
            need(stage==2 and op in (19,25,26),'unsupported fetch opcode')
            other+=1; continue
        reg=(x>>20)&31;actual.add(reg);samples+=1
        need((stage==2 and reg<16) or (stage==1 and 16<=reg<20),'fetch register')
        bit=1<<(reg if stage==2 else reg-16)
        filters=((y>>12)&3,(y>>14)&3,(y>>16)&3,(y>>18)&7)
        if filters==(3,3,3,7): inherit|=bit
        elif filters==(0,0,0,7): point|=bit
        else: raise ValueError('new filter override')
        # Non-default instruction coordinates, explicit LOD/gradient/bias,
        # non-2D and offset use require separate shader-side proof. This
        # conservative mask is not a proof of the rest of the shader.
        dim=(z>>14)&3
        need(((y>>21)&7,(y>>24)&3,(y>>26)&3,(z>>1)&1,(y>>30)&1)==(0,3,3,0,0),'new fetch attributes')
        if (x>>25)&1 or not (y>>28)&1 or (y>>29)&1 or z&1 or dim!=1 or (z>>2)&127 or (z>>16)&32767:
            complex_mask|=bit
    expected={i+(16 if stage==1 else 0) for i in reflected}
    need(actual==expected,'fetch/reflection mismatch')
    need(not (inherit&point),'mixed filter use within a source register')
    return inherit,point,complex_mask,samples,other,vertex_fetch


def verify_native_preset_witness(pc, image):
    need(hashlib.sha256(pc).hexdigest()=='6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233', 'PC executable')
    need(hashlib.sha256(image).hexdigest()=='aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29', 'USA image')
    # PC .data virtual address 84c000, raw offset 44b000.
    native=struct.unpack_from('<28I',pc,0x85d390-0x84c000+0x44b000)
    need(native==(1,1,1,1,2,2,1,1,2,2,2,1,2,2,2,1,3,2,2,2,3,2,2,4,3,2,2,8),'PC preset rows')
    source=struct.unpack_from('>28I',image,0x82e30120-0x82000000)
    need(source==(0,0,0,1,1,1,0,1,1,1,1,1,1,1,1,1,4,1,1,2,4,1,1,4,4,1,1,8),'USA preset rows')
    for data,base,start,end,digest in (
        (pc,0x400e00,0x5dec37,0x5dece1,'d57fbe70366f42de1418e927ca1e80938ac9ca153fa601ed285eed60325e6607'),
        (image,0x82000000,0x82675e00,0x82675f14,'59dfa7fe4d0cf638e31f31f5559e67e31982b8c9ca105454f459f49e6dbce3ac'),
        (image,0x82000000,0x8287dad0,0x8287db90,'c041e2536124c4284d22bacaa5cfe31c1b3c7b3eb3e899fb3fae462e7fcac464'),
        (image,0x82000000,0x8287dc60,0x8287dd20,'634cabef0e5faa24e5e7e68eae5d3b0ade0aadb9dc9aa19ceaa3973b4f8ceea4'),
        (image,0x82000000,0x8287dee0,0x8287df48,'a71ce19ec7d1ef176fcf6aa0d90f274c9a4183a040a3a0578f0603aa025c2abf'),
    ):
        need(hashlib.sha256(data[start-base:end-base]).hexdigest()==digest,'original setter body')


def build(index,archive,mat):
    need(tuple(hashlib.sha256(x).hexdigest() for x in (index,archive,mat))==PINS,'source SHA256')
    offsets=struct.unpack_from('>53I',index,4)
    lo,hi=next((b,c) for a,b,c in zip(offsets[::2],offsets[1::2],offsets[2::2]) if index[a:b].split(b'\0')[0]==b'ShaderEffects')
    n=struct.unpack_from('>I',index,lo)[0];need(n==233 and hi-lo==4+16*n,'index group')
    ids=struct.unpack_from('>233I',index,lo+4)
    ext=[struct.unpack_from('>III',index,lo+4+4*n+12*j) for j in range(n)]
    need(mat[:8]==b'HSM3MAT1' and struct.unpack_from('<III',mat,8)==(1,2597,27132),'MAT1 header')
    runs=list(struct.iter_unpack('<7I',mat[20+2597*28:])); expected={}
    for e,o,_,_,_,first,count in struct.iter_unpack('<7I',mat[20:20+2597*28]):
        expected[e,o]=tuple(sum(1<<reg for reg in {r[4]+k for r in runs[first:first+count] if r[0]==stage and r[1]==3 for k in range(r[5])}) for stage in (1,2))
    rows=[]; totals=[0]*6
    for e,(off,size,res) in sorted(zip(ids,ext)):
        need(not res and off>=4 and size and off+size<=len(archive),'effect extent')
        raw=archive[off:off+size]; pos=0
        def take(fmt):
            nonlocal pos
            length=struct.calcsize('>'+fmt);need(pos+length<=len(raw),'effect fields');v=struct.unpack_from('>'+fmt,raw,pos);pos+=length;return v
        def name():
            nonlocal pos
            end=raw.find(b'\0',pos,min(pos+257,len(raw)));need(end>pos,'effect name');s=raw[pos:end];pos=end+1;return s
        need(zlib.crc32(name().upper())==e,'effect ID');h=take('6B4H');need(h[0]==h[1]==h[2]==h[5] and h[3]==3,'effect header')
        for _ in range(h[0]):name();take('IHH5B')
        stages=[[],[]]
        for stage in (1,2):
            for _ in range(h[stage]):
                name();length,=take('I');need(0<length<=len(raw)-pos,'program size')
                stages[stage-1].append(decode(raw[pos:pos+length],stage));pos+=length
        for count,fmt in ((h[7]+h[8],'II4B'),(h[9]+h[4],'2H'),(h[6],'4B')):
            for _ in range(count):take(fmt)
        for group in range(3):
            desc=take('IHH10B5H');need(desc[0]==group,'group');take(f'{2*desc[1]}I')
        for _ in range(h[5]):
            count,hashes=take('2I');take(f'{hashes}I');take(f'{4*count}I')
        need(pos==len(raw),'effect tail')
        for ordinal,(vs,ps) in enumerate(zip(*stages)):
            need((vs[0]|vs[1],ps[0]|ps[1])==expected.pop((e,ordinal)),'MAT1 sampler mismatch')
            need(not vs[1] and not vs[4],'vertex sampler profile')
            totals[0]+=vs[3];totals[1]+=ps[3];totals[2]+=ps[4];totals[3]+=vs[5];totals[4]+=bool(ps[1]);totals[5]+=bool(ps[2] or ps[4])
            rows.append(struct.pack('<II8H',e,ordinal,vs[0],vs[2],ps[0],ps[1],ps[2],ps[3],ps[4],vs[3]))
    need(not expected and len(rows)==2597 and totals[:5]==[1,4773,7,7867,3],'corpus census')
    print('VS texture, PS texture, special, vertex, forced passes, complex passes:',totals)
    return b'HSM3SFP1'+struct.pack('<II',1,len(rows))+b''.join(rows)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('index','effects','material','pc','image','output'):p.add_argument(name,type=Path)
    a=p.parse_args();verify_native_preset_witness(a.pc.read_bytes(),a.image.read_bytes());data=build(a.index.read_bytes(),a.effects.read_bytes(),a.material.read_bytes())
    with a.output.open('xb') as f:f.write(data)
    print(len(data),hashlib.sha256(data).hexdigest())
