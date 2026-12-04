#!/usr/bin/env python3
"""Reproduce the existing authenticated SM3 material ABI from retail USA ARC and saved HEORMAT2, without recompiling shaders."""
import argparse, hashlib, struct, zlib, zipfile, json
from pathlib import Path
from collections import Counter
INDEX_SHA='ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
ARC_SHA='c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd'
LEDGER_SHA='a0ca20fce21a1eb9a5159a40205e0d7f92c970fdf7506a0834432e2d4e20b03d'
TABLE_SHA='d33534af3c22f7b5bf1e7ccf3484570725ff6ff8fca00986d87ce9c70fb00c92'
def need(ok,msg):
 if not ok:raise ValueError(msg)
def sha(raw):return hashlib.sha256(raw).hexdigest()
def source_rows(idx,arc):
 need(sha(idx)==INDEX_SHA and sha(arc)==ARC_SHA,'original USA index/ShaderEffects identity')
 need(struct.unpack_from('>I',idx)[0]==52,'index count');o=struct.unpack_from('>53I',idx,4)
 need(o[0]==216 and o[-1]==len(idx)-4 and all(a<b for a,b in zip(o,o[1:])) and struct.unpack_from('>I',idx,o[-1])[0]==1000,'index boundaries')
 rows=None
 for a,b,c in zip(o[::2],o[1::2],o[2::2]):
  if idx[a:b].rstrip(b'\0')!=b'ShaderEffects':continue
  n,=struct.unpack_from('>I',idx,b);need(n==233 and c-b==4+16*n,'ShaderEffects count');keys=struct.unpack_from('>233I',idx,b+4)
  rows={k:struct.unpack_from('>III',idx,b+4+4*n+12*j) for j,k in enumerate(keys)}
 need(rows is not None and len(rows)==233,'ShaderEffects rows')
 end,=struct.unpack_from('<I',arc);n,=struct.unpack_from('>I',arc,end);need(n==233,'ARC footer')
 at=end+4;last=4
 for off,size,reserved in sorted(rows.values()):
  need(not reserved and off>=last and size>0 and off+size<=end,'ARC bounds');last=off+size
 need(last==end,'ARC payload end')
 for k,(off,size,_) in sorted(rows.items()):
  need(struct.unpack_from('>III',arc,at)==(k,off,size),'ARC directory identity');at+=12
  z=arc.find(b'\0',at,min(at+512,len(arc)));need(z>at,'ARC directory name');at=z+13
 need(len(arc)-at<32 and not any(arc[at:]),'ARC padding')
 return rows

def parse_ledger(raw):
 need(sha(raw)==LEDGER_SHA and raw[:8]==b'HEORMAT2' and struct.unpack_from('<II',raw,8)==(2597,2) and len(raw)==16+72*2597,'source ledger identity')
 result={}
 for at in range(16,len(raw),72):
  e,o=struct.unpack_from('<II',raw,at);need((e,o) not in result,'duplicate source pair');result[e,o]=(raw[at+8:at+40].hex(),raw[at+40:at+72].hex())
 return result

def material_table(index,archive,ledger):
 # Share the already-validated typed codecs. The private bank manifest is
 # unnecessary here because every retail shader is checked against HEORMAT2.
 from sm3_effect_pass_catalog import header
 from sm3_source_contract import bindings
 from sm3_effect_tail_layout import decode_tail
 from sm3_material_sources import recover
 from pack_sm3_material_runs import encode
 rows=source_rows(index,archive);pairs=parse_ledger(ledger);seen=set();passes=[];totals=Counter();common=None
 for key,(off,size,_) in sorted(rows.items()):
  raw=archive[off:off+size];name,h,tech,at=header(raw,key,'>');programs={'VS':[],'PS':[]}
  for stage in programs:
   for ordinal in range(len(tech)):
    z=raw.find(b'\0',at,min(at+129,len(raw)));need(z>at and z+5<=len(raw),'program label');at=z+1
    n,=struct.unpack_from('>I',raw,at);at+=4;need(36<=n<=len(raw)-at,'program extent');data=raw[at:at+n];at+=n
    expected=pairs[key,ordinal][stage=='PS'];need(sha(data)==expected,'original shader identity')
    programs[stage].append((expected,bindings(data,stage)))
  tail=decode_tail(raw[at:],bytes.fromhex(h),'>');group=tail['parameter_groups'][0]
  if common is None:common=group
  need(group==common and group[0][1:3]==(42,1328),'global material schema')
  for ordinal in range(len(tech)):
   ident=(key,ordinal);need(ident not in seen,'duplicate effect pass');seen.add(ident)
   stages={}
   for stage in ('VS','PS'):
    digest,params=programs[stage][ordinal];r=recover(tail,ordinal,stage.lower(),params,'xbox')
    stages[stage.lower()]=dict(r,source_sha256=digest)
    totals['ordinary']+=len(r['bindings']);totals['special']+=len(r['special']);totals['boolean']+=sum(x['register_set']==0 for x in r['bindings'])
   passes.append(dict(effect=key,ordinal=ordinal,group_slots=[g[0][2]//16 for g in tail['parameter_groups']],stages=stages))
 need(seen==set(pairs) and totals=={'ordinary':26700,'special':432,'boolean':6},'source material coverage')
 result=encode({'format':'HulkPC-original-material-sources-v1','runtime_verified':False,'platforms':{'xbox':passes}})
 need(len(result)==832432 and sha(result)==TABLE_SHA,'runtime material table identity');return result

def main():
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--index',type=Path,required=True);p.add_argument('--archive',type=Path,required=True);p.add_argument('--ledger',type=Path,required=True,help='HEORMAT2.bin or saved ZIP containing it');p.add_argument('--out',type=Path,required=True);a=p.parse_args()
 out=a.out.resolve();root=Path(__file__).resolve().parents[3] if len(Path(__file__).resolve().parents)>3 else None
 # The output is a private game-derived table, never overwrite any input.
 need(not out.exists() and all(out!=v.resolve() for v in (a.index,a.archive,a.ledger)) and
      (root is None or root==Path('/') or (out!=root and root not in out.parents)),'fresh private output outside source repository')
 if zipfile.is_zipfile(a.ledger):
  with zipfile.ZipFile(a.ledger) as z:
   matches=[n for n in z.namelist() if n in ('HEORMAT2.bin','eor_offline/HEORMAT2.bin')];need(len(matches)==1,'ledger member');ledger=z.read(matches[0])
 else:ledger=a.ledger.read_bytes()
 raw=material_table(a.index.read_bytes(),a.archive.read_bytes(),ledger);out.parent.mkdir(parents=True,exist_ok=True)
 with out.open('xb') as f:f.write(raw)
 print(json.dumps({'bytes':len(raw),'sha256':sha(raw),'passes':2597,'runs':27132,'runtime_verified':False}))
if __name__=='__main__':main()
