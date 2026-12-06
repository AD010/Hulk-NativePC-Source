#!/usr/bin/env python3
"""Audit retail USA bone descriptors and recovered float-register routes.

Output is test metadata only, never a new shader or executable resource.
Exact inputs are required. Run without Python -O (audit assertions are gates).
"""
import argparse
import pathlib
import struct as s
import hashlib
import collections as c
import zlib

if not __debug__:
    raise RuntimeError('audit assertions must be enabled')
parser = argparse.ArgumentParser(description=__doc__)
for name in ('index', 'effects', 'material_runs', 'out'):
    parser.add_argument('--'+name.replace('_','-'), type=pathlib.Path, required=True)
args = parser.parse_args()
b = args.index.read_bytes()
a = args.effects.read_bytes()
mat = args.material_runs.read_bytes()
assert hashlib.sha256(b).hexdigest()=='ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
assert hashlib.sha256(a).hexdigest()=='c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd'
assert hashlib.sha256(mat).hexdigest()=='d33534af3c22f7b5bf1e7ccf3484570725ff6ff8fca00986d87ce9c70fb00c92'
o=s.unpack_from('>53I',b,4)
for x,y,z in zip(o[::2],o[1::2],o[2::2]):
 if b[x:y].split(b'\0')[0]!=b'ShaderEffects':continue
 n,=s.unpack_from('>I',b,y);g=dict(zip(s.unpack_from('>'+str(n)+'I',b,y+4),s.iter_unpack('>III',b[y+4+4*n:z])));assert len(g)==233 and max(p+sz for p,sz,_ in g.values())==int.from_bytes(a[:4],'little')
n,r=s.unpack_from('<II',mat,12);p=20+28*n;rr=list(s.iter_unpack('<7I',mat[p:]));passes={(e,o):(m,rr[f:f+k]) for e,o,g0,m,l,f,k in s.iter_unpack('<7I',mat[20:p])};assert len(passes)==2597
B=0xb27c0d61;L=0xb8890bac;stats=c.Counter(); layouts=c.Counter(); runs=c.Counter();fixtures=[]
for k,(off,size,zero) in sorted(g.items()):
 assert not zero
 raw=a[off:off+size];p=raw.index(0)+1;name=raw[:p-1];assert zlib.crc32(name.upper())==k;h=s.unpack_from('>6B4H',raw,p);p+=14;assert h[0]==h[1]==h[2]==h[5] and h[3]==3
 for i in range(h[0]):
  end=raw.index(0,p);label=raw[p:end];p=end+1;f=s.unpack_from('>IHH5B',raw,p);p+=13;assert f[0]==zlib.crc32(label) and f[3:6]==(i,i,i)
 for i in range(2*h[0]):
  p=raw.index(0,p)+1;n,=s.unpack_from('>I',raw,p);p+=4+n;assert p<=len(raw)
 p+=12*(h[7]+h[8])+4*(h[9]+h[4]+h[6]);params=None
 for j in range(3):
  d=s.unpack_from('>IHH10B5H',raw,p);p+=28;n=d[1];hs=s.unpack_from('>'+str(n)+'I',raw,p);p+=4*n;vs=s.unpack_from('>'+str(n)+'I',raw,p);p+=4*n
  if j==1:params=dict(zip(hs,vs));slots=d[2]//16
 assert params is not None
 # ensure complete tail is accounted for
 for _ in range(h[5]):
  count,hashes=s.unpack_from('>2I',raw,p);p+=8+4*hashes+16*count
 assert p==len(raw)
 if B in params or L in params:
  assert B in params and L in params;cur=params[B]&1023;prev=params[L]&1023
  assert params[B]&~1023==params[L]&~1023==0xdf287c00 and prev==cur+124 and prev+124<=slots
  assert all(not cur<=v&1023<prev+124 for nm,v in params.items() if nm not in (B,L));stats['effects_with_bone_descriptor']+=1;layouts[slots,cur,prev]+=1
 else:cur=prev=None
 for o in range(h[0]):
  m,rows=passes[k,o];assert m==slots
  bone=[r for r in rows if r[6] in (B,L)]
  if not bone:continue
  stats['passes_with_bone_runs']+=1
  for r in bone:
   runs[(r[6],r[0],r[1],r[2],r[4],r[5])]+=1
   assert cur is not None and r[:4]==(1,2,1,cur if r[6]==B else prev) and r[5]==124
  assert len(bone)==1 and bone[0][6]==B
  fixtures.append((k,o,slots,cur,prev,rows))
print(stats, 'layouts',layouts,'runs',runs)
print('metal passes',sum(k==0x1ad626d2 for k,o,*_ in fixtures))
# Fixture contains only metadata, no game shaders or assets. Used locally.
out=bytearray(s.pack('<8sI',b'BONEFX01',len(fixtures)))
for k,o,slots,cur,prev,rows in fixtures:
 out+=s.pack('<6I',k,o,slots,cur,prev,len(rows))
 for row in rows:out+=s.pack('<7I',*row)
with args.out.open('xb') as output:
    output.write(out)
print('fixture',len(out),hashlib.sha256(out).hexdigest())
