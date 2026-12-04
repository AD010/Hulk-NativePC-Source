#!/usr/bin/env python3
"""Build Metal/Plastic source sampler gamma plans from authenticated saved banks.
No game archive is changed, no shader is re-extracted or recompiled.
"""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
import mmap
from pathlib import Path
import re
import struct
import zipfile
import zlib
import tempfile

PINS={
    'index':'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
    'textures':'fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e',
    'wire':'0a6e9d2c4f125402abd47450a83ae843c5d0735554e7d4dc6cdc76c93454ea56',
    'material':'d33534af3c22f7b5bf1e7ccf3484570725ff6ff8fca00986d87ce9c70fb00c92',
    'aot':'befe092d04f440c811e75226bebcb76dd139af0d13a1cfee49c02eccf88bc8b1',
}
EFFECTS={0x37363679:(0x4d82b383,6),0xdfd34f61:(0x2d7fc44c,5)}
SIGNS={(0,0,0,0):0,(3,3,3,0):1,(1,1,1,1):2}

def require(ok,reason):
    if not ok:raise ValueError(reason)

def digest(data):return hashlib.sha256(data).hexdigest()

def tex_index(b):
    require(len(b)==534176 and struct.unpack_from('>I',b)[0]==52,'index header')
    o=struct.unpack_from('>53I',b,4)
    require(o[0]==216 and o[-1]==len(b)-4,'index bounds')
    for a,c,d in zip(o[::2],o[1::2],o[2::2]):
        require(a<c<d,'index range')
        if b[a:c].split(b'\0')[0]!=b'Textures':continue
        n=struct.unpack_from('>I',b,c)[0]
        require(n==6669 and d-c==4+16*n,'texture group')
        keys=struct.unpack_from('>6669I',b,c+4)
        require(all(x<y for x,y in zip(keys,keys[1:])),'texture key order')
        return dict(zip(keys,struct.iter_unpack('>3I',b[c+4+4*n:d])))
    raise ValueError('texture group not found')

def sampler_names(spv):
    require(len(spv)>=20 and len(spv)%4==0,'SPIRV extent')
    words=struct.unpack('<%dI'%(len(spv)//4),spv)
    require(words[0]==0x07230203 and words[4]==0,'SPIRV header')
    slots=set();at=5
    while at<len(words):
        n,op=words[at]>>16,words[at]&65535
        require(n and n<=len(words)-at,'SPIRV instruction')
        if op==5:
            require(n>=3,'OpName extent')
            raw=struct.pack('<%dI'%(n-2),*words[at+2:at+n])
            name,sep,tail=raw.partition(b'\0')
            require(sep and not any(tail),'OpName string')
            m=re.fullmatch(rb'HulkTexture(?:1D|2D|Cube)_s([0-9]+)',name)
            if m:
                slot=int(m[1]);require(slot<16 and slot not in slots,'sampler slot')
                slots.add(slot)
        at+=n
    return slots

def build(paths,out):
    paths={k:Path(v).resolve() for k,v in paths.items() if k in PINS}
    out=Path(out).resolve();root=Path(__file__).resolve().parents[2]
    require(not out.exists() and all(out!=v and out not in v.parents and v not in out.parents for v in paths.values())
            and (root==Path('/') or out!=root and root not in out.parents),'fresh private output')
    for k,v in paths.items():
        with v.open('rb') as f:require(hashlib.file_digest(f,'sha256').hexdigest()==PINS[k],'source identity '+k)
    rows=tex_index(paths['index'].read_bytes())
    wire=paths['wire'].read_bytes();material=paths['material'].read_bytes()
    require(wire[:16]==b'HSM3WIR1'+struct.pack('<2I',1,3662),'wire header')
    keys={};at=16;count=0
    while at<len(wire):
        model,ordinal,key,n=struct.unpack_from('<4I',wire,at);at+=16
        require(n in (40,52) and at+n<=len(wire),'wire extent')
        raw=wire[at:at+n];at+=n;count+=1
        cls,a,b,c,*ids=struct.unpack_from('>8I',raw)
        require((cls,a,b,c,n) in ((0x4d82b383,5,7,4,52),(0x2d7fc44c,1,6,4,40))
                and zlib.crc32(raw)==key,'wire identity')
        require(key not in keys or keys[key]==(cls,tuple(ids)),'material key collision')
        keys[key]=(cls,tuple(ids))
    require(count==3662 and len(keys)==978,'material inventory')
    needids={t for _,ids in keys.values() for t in ids}
    require(len(needids)==1328,'texture inventory')
    signs={}
    with paths['textures'].open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as data:
        for tid in sorted(needids):
            off,n,z=rows[tid]
            require(not z and 4<=off and 56<=n<=len(data)-off and data[off:off+4]==b'LFXT','texture record')
            w=struct.unpack_from('>I',data,off+n-52+28)[0]
            sig=tuple((w>>(2+2*i))&3 for i in range(4))
            require(sig in SIGNS,'unknown source sign')
            signs[tid]=SIGNS[sig]
    require(Counter(signs.values())=={0:656,1:657,2:15},'sign census')
    require(material[:20]==b'HSM3MAT1'+struct.pack('<3I',1,2597,27132),'material header')
    passes=list(struct.iter_unpack('<7I',material[20:20+28*2597]))
    runs=list(struct.iter_unpack('<7I',material[20+28*2597:]))
    catalog=[];variants=set();specs=[]
    with zipfile.ZipFile(paths['aot']) as pack:
        ledger=pack.read('HEORMAT2.bin')
        require(digest(ledger)=='a0ca20fce21a1eb9a5159a40205e0d7f92c970fdf7506a0834432e2d4e20b03d','ledger identity')
        pair={(e,o):(v.hex(),p.hex()) for e,o,v,p in struct.iter_unpack('<II32s32s',ledger[16:])}
        manifest=json.loads(pack.read('aot/aot_manifest.json'))
        sources={(x['source_sha256'],x['stage']):x for x in manifest['compiled']}
        for effect,ordinal,g0,g1,g2,first,n in passes:
            if effect not in EFFECTS:continue
            cls,base=EFFECTS[effect];rr=runs[first:first+n]
            require(g1==base+4,'material slot size')
            route=[(st,g,s+i,r+i) for st,rs,g,s,r,c,_ in rr if rs==3 for i in range(c)]
            require(len({(st,r) for st,g,s,r in route})==len(route),'duplicate sampler destination')
            names=[]
            for st,stage in ((1,'VS'),(2,'PS')):
                source=pair[effect,ordinal][st-1]
                meta=sources[source,stage]
                spv=pack.read('aot/'+meta['private_spirv'])
                require(digest(spv)==meta['spirv_sha256'],'SPIRV identity')
                actual=sampler_names(spv)
                require(actual=={r for ss,g,s,r in route if ss==st},'source sampler ABI mismatch')
                names.append(source)
            patterns=set()
            for key,(c,ids) in sorted(keys.items()):
                if c!=cls:continue
                # One mask per stage, for gamma, already signed-converted
                # float payloads, known owners, and externally owned slots.
                gamma=[0,0];signed=[0,0];known=[0,0];external=[0,0]
                for st,g,s,r in route:
                    i=st-1;bit=1<<r
                    if g!=1:external[i]|=bit;continue
                    require(base<=s<base+4,'material texture slot')
                    known[i]|=bit;mode=signs[ids[s-base]]
                    if mode==1:gamma[i]|=bit
                    elif mode==2:signed[i]|=bit
                pattern=tuple(gamma+signed+known+external)
                patterns.add(pattern)
                catalog.append((effect,ordinal,key,*pattern))
            for gamma_v,gamma_p,signed_v,signed_p,known_v,known_p,ext_v,ext_p in sorted(patterns):
                for st,gamma,ext in ((1,gamma_v,ext_v),(2,gamma_p,ext_p)):
                    # External owners are not assigned gamma at staging.
                    # Enumerate only possible PWL masks for later selection.
                    subset=ext
                    while True:
                        mask=gamma|subset
                        if mask:variants.add((effect,ordinal,st,mask,names[st-1]))
                        if not subset:break
                        subset=(subset-1)&ext
            specs.append({'effect':effect,'ordinal':ordinal,'patterns':len(patterns),'source_shader_sha256':names,
                          'sampler_routes':route})
    require(len(specs)==41 and sum(x['patterns'] for x in specs)==65,'pass census')
    catalog.sort()
    require(len({r[:3] for r in catalog})==len(catalog),'duplicate pass/material')
    # 8 byte magic, version/count; per-key texture mode and per-pass masks.
    # Preserve signed class rather than treating it as an RGB gamma texture.
    table=b'HSM3SGN1'+struct.pack('<2I',1,len(signs))+b''.join(struct.pack('<2I',k,v) for k,v in signs.items())
    plan=b'HSM3GAM1'+struct.pack('<2I',1,len(catalog))+b''.join(struct.pack('<3I8H',*r) for r in catalog)
    report={'format':'HulkPC-source-world-gamma-plan-v1','textures':1328,'gamma_textures':657,'linear_textures':656,
            'signed_textures':15,'passes':41,'material_pass_rows':len(catalog),
            'patterns':65,'variant_requests':[{'effect':e,'ordinal':o,'stage':st,'mask':m,'source_sha256':s}
                 for e,o,st,m,s in sorted(variants)],
            'passes_detail':specs,'sign_bank_sha256':digest(table),'plan_sha256':digest(plan),
            'external_sampler_modes_require_live_witness':True,'fxc_compiled':False,'runtime_verified':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';stage.mkdir()
        (stage/'HSM3SGN1.bin').write_bytes(table)
        (stage/'HSM3GAM1.bin').write_bytes(plan)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n')
        stage.rename(out)
    return report

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in PINS:p.add_argument('--'+k,type=Path,required=True)
    p.add_argument('--out',type=Path,required=True)
    a=p.parse_args();r=build(vars(a),a.out)
    print(json.dumps({k:v for k,v in r.items() if k not in ('variant_requests','passes_detail')},indent=2))
