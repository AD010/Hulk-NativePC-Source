"""Typed retail EoR particle graph reader and conservative PC candidate encoder."""
import struct,collections,zlib
CLASSES={zlib.crc32(n.encode()):n for n in ('EStorable','EParticleEmitShape','EFSizeVarianceCurve','EFCurve','EColorCurve','EParticleEffectType','EParticleEmitShapePoint','EFUniformSizeVarianceCurve','EFVarianceCurve','EKeyedCurve','EConstantCurve','EKeyedColorVarianceCurve','EFIndependentSizeVarianceCurve','EParticleEmitShapeRing','EFVec3VarianceCurve','ESplineCurve')}
class R:
 def __init__(self,b,e,target=None):
  self.b=b;self.e=e;self.target=target or e;self.at=0;self.out=bytearray();self.graphs=[];self.classes=collections.Counter();self.types=collections.Counter();self.roots=[];self.sounds=[];self.materials=[]
  if e not in ('<','>') or self.target not in (e,'<'):raise ValueError('platform')
 def read(self,fmt):
  n=struct.calcsize(self.e+fmt)
  if self.at+n>len(self.b):raise ValueError(('extent',self.at,fmt))
  v=struct.unpack_from(self.e+fmt,self.b,self.at);self.at+=n;self.out.extend(struct.pack(self.target+fmt,*v));return v[0] if len(v)==1 else v
 def words(self,n):return [self.read('I') for _ in range(n)]
 def ref(self,n=None):
  v=self.read('I')
  if n is not None:
   if v>n:raise ValueError(('ref',self.at-4,v,n))
  elif v:self.graph(v)
  return v
 def variance(self,n=None):
  v=self.read('HHH')
  if v!=(0,0,0):raise ValueError(('version',self.at-6,v))
  self.ref(n);self.ref(n)
 def arr(self,m=1):
  c=self.read('I')
  if c>10000:raise ValueError(('array',self.at-4,c))
  self.words(c*m)
 def graph(self,n):
  if not 0<n<=10000:raise ValueError(('graph count',self.at,n))
  start=self.at;cl=[];seen=set();total=0
  while total<n:
   h,v,c=self.read('IHI');name=CLASSES.get(h)
   if not name or h in seen or v!=0 or total+c>n:raise ValueError(('class',self.at-10,hex(h),v,c,total,n))
   seen.add(h);total+=c;cl.extend([name]*c)
  for name in cl:
   self.classes[name]+=1
   if name=='EParticleEffectType':
    off=self.at;outoff=len(self.out);flags=self.words(18)[0]
    for _ in range(8):self.ref(n)
    self.variance(n);self.variance(n)
    texture=self.read('I');extra=self.words(3) if self.e=='>' else []
    if self.e!=self.target:
     if any(extra):raise ValueError('nonzero Xbox material extension')
     del self.out[-12:]
     struct.pack_into('<I',self.out,outoff,flags&0xff800000)
    word=self.read('I');self.materials.append((flags,texture,tuple(extra),word));self.words(1);self.read('B');self.words(2);self.read('BBB')
    self.ref(n);self.words(4);self.ref(n);self.words(1);self.read('B');self.words(6);self.ref(n);self.words(5);self.read('BBBB')
    self.roots.append((off,self.at))
   elif name=='EParticleEmitShapePoint':pass
   elif name=='EParticleEmitShapeRing':self.words(10)
   elif name in ('EFUniformSizeVarianceCurve','EFVarianceCurve'):
    self.ref(n);self.ref(n)
   elif name in ('EFIndependentSizeVarianceCurve','EFVec3VarianceCurve'):
    for _ in range(6):self.ref(n)
   elif name=='EConstantCurve':self.words(1)
   elif name=='ESplineCurve':self.words(4)
   elif name=='EKeyedCurve':self.arr()
   elif name=='EKeyedColorVarianceCurve':self.words(1);self.arr(4);self.arr()
   else:raise ValueError(('abstract',name))
   marker=self.read('B')
   if marker!=0xb7:raise ValueError(('marker',self.at-1,name,hex(marker)))
  root=self.read('I')
  if root>=n:raise ValueError(('root',self.at-4,root,n))
  self.graphs.append((start,self.at,n))
 def parse(self):
  self.words(2);count=self.read('I')
  if count>1024:raise ValueError(('emitter count',count))
  for i in range(count):
   ident,typ,time=self.read('III');self.types[typ]+=1
   if typ==1:self.ref()
   elif typ==3:self.sounds.append(self.read('I'))
   elif typ==4:self.words(7)
   elif typ==5:self.words(3);self.variance()
   elif typ==6:self.words(1);self.read('B');self.words(2);self.read('B');self.words(1);self.variance()
   elif typ!=0:raise ValueError(('type',self.at,typ))
  self.words(6)
  if self.at!=len(self.b):raise ValueError(('trailing',self.at,len(self.b)))


def record(raw,key,order,target=None):
 if not 14<=len(raw)<=4<<20:raise ValueError('particle record extent')
 header=b'\x01\0\0\0\0\0' if order=='<' else b'\0\x01\0\0\0\0'
 if raw[:6]!=header:raise ValueError('particle platform header')
 z=raw.find(b'\0',6,246);name=raw[6:z]
 if z<=6 or not all(32<=c<127 for c in name) or zlib.crc32(name.upper())!=key:raise ValueError('particle name identity')
 r=R(raw[z+1:],order,target);r.parse()
 result=(b'\x01\0\0\0\0\0' if r.target=='<' else header)+name+b'\0'+r.out
 if r.target==order and result!=raw:raise ValueError('particle replay mismatch')
 return bytes(result),r


def candidate(raw,key,flags,textures,sounds):
 _,r=record(raw,key,'>')
 for f,t,extra,w in r.materials:
  if any(extra) or w or f&0xff800000 not in flags or t not in textures:raise ValueError('unsupported PC material witness')
 if any(s not in sounds for s in r.sounds):raise ValueError('missing PC sound reference')
 payload,encoded=record(raw,key,'>','<');_,pc=record(payload,key,'<')
 if pc.classes!=r.classes or pc.types!=r.types or pc.sounds!=r.sounds or pc.materials!=[(f&0xff800000,t,(),w) for f,t,_,w in r.materials]:raise ValueError('particle candidate roundtrip')
 return payload
