#!/usr/bin/env python3
"""Compare native predication stores to the owner's pinned USA PPC image.
Usage: python tests/predication_diff.py mapped.pe path/to/bridge.so
No original code bytes or game data are distributed.
"""
import ctypes as C,struct,hashlib,random,sys
from pathlib import Path
raw=Path(sys.argv[1]).read_bytes();BASE=0x82000000;START=0x8288a79c;END=0x8288a8c0;M=0xffffffff
assert hashlib.sha256(raw).hexdigest()=='aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29'
def sign(x,n):return x-(1<<n) if x&(1<<(n-1)) else x

def ppc(x):
 r=[0]*32;r[31]=0x10000;r[4]=x[2];cr=[0]*32;pc=START;trace=[]
 mem={0x2abc:x[0],0x2f9b:x[1],0x30:0x1000,0x38:0x2000}
 mem.update({0x3098+4*i:x[3+i] for i in range(5)});mem.update({0x31b8+4*i:x[8+i] for i in range(5)})
 def compare(f,a,b):cr[f*4:f*4+4]=[a<b,a>b,a==b,False]
 while pc not in (END, END+8):
  w=struct.unpack_from('>I',raw,pc-BASE)[0];op=w>>26;t=(w>>21)&31;a=(w>>16)&31;b=(w>>11)&31;imm=w&65535;nxt=pc+4
  if op==14:r[t]=((r[a] if a else 0)+sign(imm,16))&M
  elif op in (10,11):compare((w>>23)&7,r[a] if op==10 else sign(r[a],32),imm if op==10 else sign(imm,16))
  elif op in (32,34):r[t]=mem[r[a]+sign(imm,16)-0x10000]&(255 if op==34 else M)
  elif op in (36,38):
   dst=r[a]+sign(imm,16)-0x10000;v=r[t]&(255 if op==38 else M);mem[dst]=v;trace.append((dst,v))
  elif op in (20,21):
   sh=b;mb=(w>>6)&31;me=(w>>1)&31;mask=sum(1<<(31-i) for i in range(32) if mb<=i<=me);v=r[t];v=((v<<sh)|(v>>(32-sh)))&mask;r[a]=v if op==21 else (r[a]&~mask)|v
   if w&1:compare(0,sign(r[a],32),0)
  elif op==31:
   xo=(w>>1)&1023
   if xo==32:compare((w>>23)&7,r[a],r[b])
   elif xo==444:r[a]=r[t]|r[b]
   else:raise AssertionError((hex(pc),xo))
  elif op==16:
   assert t in (4,12)
   if bool(cr[a])==bool(t&8):nxt=pc+sign(w&0xfffc,16)
  elif op==18:
   assert not w&1;nxt=pc+sign(w&0x03fffffc,26)
  else:raise AssertionError((hex(pc),hex(w),op))
  pc=nxt
 return trace
lib=C.CDLL(str(Path(sys.argv[2]).resolve()));lib.run.argtypes=[C.POINTER(C.c_uint32),C.POINTER(C.c_uint32)];lib.run.restype=C.c_int
rnd=random.Random(6534)
for i in range(50000):
 current=[rnd.choice([0,rnd.getrandbits(32)]) for _ in range(5)];saved=[rnd.choice([v,0,rnd.getrandbits(32)]) for v in current]
 x=[i%256,rnd.choice([0,0,1,255]),rnd.choice([0,0,1,3,rnd.getrandbits(32)]),*current,*saved]
 out=(C.c_uint32*16)();n=lib.run((C.c_uint32*13)(*x),out);actual=[(out[2*j],out[2*j+1]) for j in range(n)]
 expected=ppc(x)
 assert expected==actual,(x,expected,actual)
print('50000 PPC differential cases matched exact ordered device stores')
