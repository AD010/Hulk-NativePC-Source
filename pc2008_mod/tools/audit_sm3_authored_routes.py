#!/usr/bin/env python3
"""Read-only corpus coverage of generic authored SM3 routes (not Draw success)."""
import argparse
from collections import Counter,defaultdict
import hashlib
import json
from pathlib import Path
import struct

PINS={
 'materials':'ea924a650020c22097dd3ae6341af7052f6500a53f30245bfea770bac95b36b5',
 'runs':'d33534af3c22f7b5bf1e7ccf3484570725ff6ff8fca00986d87ce9c70fb00c92',
 'signs':'58ae75638c9d82834f5bfd39182ada8378ad45a3409eda7754f4a044c3e668c3',
 'old_signs':'7f9a24512cf1f8a9c1a2d9dba9f8b05a41d4a6e76f7781811c62441c7a01aa88',
}
CATALOGS={'dbea2c07e56e02dccc8263d2ee38bdf1f8a3ea96d8b712515a300a0c1325daa5',
          'fd058d5e16f133b995bac366828e35c5d94681ff8db090f9fa9e39ca90115b3c'}

def need(ok,why):
    if not ok:raise ValueError(why)

def audit(paths):
    raw={k:Path(v).read_bytes() for k,v in paths.items()}
    hashes={k:hashlib.sha256(v).hexdigest() for k,v in raw.items()}
    need(all(hashes[k]==v for k,v in PINS.items()) and hashes['catalog'] in CATALOGS,'bank identities')
    m,r,s,o,c=(raw[k] for k in ('materials','runs','signs','old_signs','catalog'))
    need(m[:16]==b'HSM3WIR2'+struct.pack('<2I',2,11622),'material header')
    need(r[:20]==b'HSM3MAT1'+struct.pack('<3I',1,2597,27132),'run header')
    need(s[:16]==b'HSM3SGN2'+struct.pack('<2I',2,6669) and o[:16]==b'HSM3SGN1'+struct.pack('<2I',1,1328),'sign headers')
    need(c[:8]==b'HSM3TEX1' and len(c)==79736,'native texture catalog')
    signs=dict(struct.iter_unpack('<2I',s[16:]));old=dict(struct.iter_unpack('<2I',o[16:]))
    native={v[0] for v in struct.iter_unpack('<7I32s',c[56:])}
    need(all(signs[k]==v for k,v in old.items()) and native==old.keys(),'source/native subset')
    passes=defaultdict(list);runs=list(struct.iter_unpack('<7I',r[20+28*2597:]))
    for effect,ordinal,g0,g1,g2,first,n in struct.iter_unpack('<7I',r[20:20+28*2597]):
        passes[effect].append((ordinal,g1,runs[first:first+n]))
    counts=Counter();rejected=Counter();ids=set();pos=16;surfaces=0
    for _ in range(11622):
        model,ordinal,cid,effect,key,slots,a,b,n,nt=struct.unpack_from('<10I',m,pos);pos+=40
        fs=[struct.unpack_from('<9I',m,pos+36*j) for j in range(n)];pos+=36*n
        fd={f[0]:f for f in fs};need(len(fd)==n,'material slot duplication');surfaces+=1
        ids.update(f[5] for f in fs if f[1]==1)
        for ord0,g1,rs in passes[effect]:
            need(g1==slots,'material slot count')
            counts['surface_passes']+=1
            floats=set();tex=[];external=False;reason=None
            for st,kind,group,slot,reg,num,crc in rs:
                if kind==3:
                    if group!=1:external=True;continue
                    for j in range(num):
                        f=fd.get(slot+j)
                        need(f is not None and f[1]==1 and f[2]==1 and (j!=0 or f[3]==crc),'texture route')
                        tex.append(f[5])
                elif group==1:
                    need(kind==2,'material nonfloat route')
                    for j in range(num):
                        f=fd.get(slot+j)
                        if f is not None and (f[1]!=0 or (j==0 and f[3]!=crc)):
                            need(f[1]==2 and f[4]>>16==0x2c and f[3]==crc==0xeb923b18 and f[5] in (0,1),'unresolved material field')
                            reason='ClampUV'
                        floats.add(slot+j)
            need(all(k in signs for k in tex),'missing full source sign')
            counts['source_signs_complete']+=1
            if reason:rejected[reason]+=1;continue
            counts['typed_routes']+=1
            if all(k in native for k in tex):counts['native_catalog_ids_present']+=1
            else:counts['native_catalog_ids_missing']+=1
            if not tex and not external:counts['untextured_routes']+=1
            if not floats:counts['no_material_floats']+=1
    need(pos==len(m) and surfaces==11622 and len(ids)==5996,'material census')
    need(dict(counts)=={'surface_passes':209624,'source_signs_complete':209624,'typed_routes':205432,
        'native_catalog_ids_present':164917,'native_catalog_ids_missing':40515,
        'untextured_routes':129011,'no_material_floats':112887} and rejected=={'ClampUV':4192},'route census drift')
    return dict(format='HulkPC-authored-route-census-v1',source_hashes=hashes,counts=dict(counts),
        rejected=dict(rejected),unique_material_texture_ids=len(ids),source_texture_signs=len(signs),
        native_texture_catalog_ids=len(native),live_draw_verified=False,game_verified=False)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in (*PINS,'catalog'):p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    print(json.dumps(audit(vars(p.parse_args())),indent=2))
