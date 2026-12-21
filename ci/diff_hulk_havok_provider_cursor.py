#!/usr/bin/env python3
"""Compare native provider cursor operations with the authenticated USA image.

Usage: python ci/diff_hulk_havok_provider_cursor.py mapped.bin probe.dll
The image and probe are local inputs. No game bytes are written or published.
"""
import ctypes
import hashlib
import random
import struct
import sys
from pathlib import Path

BASE=0x82000000
SHA='aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29'

def signed(value,bits):
    return (value^(1<<(bits-1)))-(1<<(bits-1))

def run(image,entry,words,bytes_,args):
    regs=[0]*32
    regs[3:3+len(args)]=args
    cr={}
    pc=entry
    for _ in range(48):
        w=struct.unpack_from('>I',image,pc-BASE)[0]
        op=w>>26; d=w>>21&31; a=w>>16&31; b=w>>11&31
        nxt=pc+4
        if w==0x4e800020:
            return regs[3]
        if op==32:
            regs[d]=words[(regs[a]+signed(w&65535,16))&0xffffffff]
        elif op==36:
            at=(regs[a]+signed(w&65535,16))&0xffffffff
            if at not in words: raise ValueError('unmapped word store')
            words[at]=regs[d]
        elif op==38:
            at=(regs[a]+signed(w&65535,16))&0xffffffff
            if at not in bytes_: raise ValueError('unmapped byte store')
            bytes_[at]=regs[d]&255
        elif op==14:
            regs[d]=((regs[a] if a else 0)+signed(w&65535,16))&0xffffffff
        elif op==31 and w&0x7ff in (266<<1,40<<1):
            regs[d]=((regs[a]+regs[b]) if w&0x7ff==266<<1 else (regs[b]-regs[a]))&0xffffffff
        elif op==10 or op==31 and w&0x7ff==64:
            field=w>>23&7; x=regs[a]; y=w&65535 if op==10 else regs[b]
            cr.update({field*4:x<y,field*4+1:x>y,field*4+2:x==y})
        elif op==16:
            bo=d; bi=a
            if bo not in (4,12,20) or w&3: raise ValueError('unsupported branch')
            if bo==20 or cr[bi]==(bo==12): nxt=pc+signed(w&0xfffc,16)
        elif op==19 and w&0x7ff==32:
            if d not in (4,12,20): raise ValueError('unsupported return')
            if d==20 or cr[a]==(d==12): return regs[3]
        else:
            raise ValueError(f'unsupported instruction at {pc:08x}')
        if not entry<=nxt<entry+0x60: raise ValueError('branch outside leaf')
        pc=nxt
    raise ValueError('instruction limit')

def main():
    image=Path(sys.argv[1]).read_bytes()
    if hashlib.sha256(image).hexdigest()!=SHA: raise ValueError('unexpected USA image')
    lib=ctypes.CDLL(str(Path(sys.argv[2]).resolve()))
    probe=lib.ProbeHavokProviderCursor
    u=ctypes.c_uint32
    probe.argtypes=[u,u,u]+[ctypes.POINTER(u)]*5
    probe.restype=ctypes.c_int
    rng=random.Random(2008)
    cases=[(i,o) for i in (0,1,4096,8192,0xffffffff) for o in (0,1,4095,4096,8192,8193)]
    cases.extend((rng.choice((rng.randrange(8193),0xffffffff)),rng.randrange(16385)) for _ in range(10000))
    for initial,offset in cases:
        base=0x20000; provider=0x1100; output=0x1000
        cursor=0 if initial==0xffffffff else base+initial
        words={provider+8:base,provider+12:base+8192,provider+16:base+8192,
               provider+20:cursor,output:0}
        bytes_={output:0}
        run(image,0x828ecb18,words,bytes_,[output,provider,offset])
        assert bytes_[output] in (0,1)
        cursor=words[provider+20]
        prefix=run(image,0x828ecaf0,words,bytes_,[provider])
        # A released provider is unavailable in the host API. Its raw guest
        # pointer subtraction has no meaningful host equivalent.
        available=0 if cursor<base else words[provider+16]-cursor
        requested=rng.choice((1,4096,8192,8193))
        address=run(image,0x828eca28,words,bytes_,[provider,requested,output])
        expected=(bytes_[output],prefix,available,int(bool(address)),words[output] if address else 0)
        result,p,a,acquired,size=u(),u(),u(),u(),u()
        if not probe(initial,offset,requested,*map(ctypes.byref,(result,p,a,acquired,size))):
            raise ValueError('native probe failed')
        actual=(result.value,p.value,a.value,acquired.value,size.value)
        if actual!=expected:
            raise AssertionError((initial,offset,requested,actual,expected))
    print(f'USA PPC/native Havok provider cursor differential PASS: {len(cases)} cases')

if __name__=='__main__': main()
