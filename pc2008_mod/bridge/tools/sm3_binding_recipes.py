#!/usr/bin/env python3
"""Turn the verified FXC bank into explicit host binding recipes.
No game-state values are fabricated. A recipe is not authorization to draw.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import tempfile
import zipfile

from compile_sm3_spirv import load, sha, PROFILES
from sm3_native_reflection import reflect, pair_linkage

PIN='f8a10f718f899fc730a0f8f2b524f6d6089b21a80fb3ab1eca0713996f2887ce'
ARRAYS={1:'HulkVertexConstants_HulkVertexFloats',2:'HulkPixelConstants_HulkPixelFloats'}
SAMPLER=re.compile(r'SPIRV_Cross_CombinedHulkTexture(1D|2D|Cube)_s(\d+)HulkSampler_s(\d+)')
SCALAR=re.compile(r'HulkSM3_(Bool|Swap|Spec)Bit(\d+)')


def require(ok,msg):
    if not ok:raise ValueError(msg)


def recipe(row, reflection):
    stage=reflection['stage'];host=row['host_contract']
    bindings=(reflection['ctab'] or {}).get('bindings',[])
    ops=[];unresolved=[];used=set()
    flags={v['uniform']:v for v in host.get('host_scalar_flags',[])}
    dimensions={v['uniform']:v for v in host.get('texture_dimensions',[])}
    for b in bindings:
        name=b['name'];reg=b['register'];count=b['registers'];rs=b['set']
        span={(rs,i) for i in range(reg,reg+count)}
        require(not used&span,'overlapping native binding')
        used.update(span)
        op={'symbol':name,'register':reg,'count':count,'register_set':rs}
        float_scalar=rs==2 and count==1 and b['class']==0 and b['type']==3 and b['rows']==b['columns']==b['elements']==1
        float_vector=rs==2 and count==1 and b['class']==1 and b['type']==3 and b['rows']==b['elements']==1 and b['columns']==2
        if name==ARRAYS[stage] and rs==2 and b['class']==1 and b['type']==3 and b['rows']==1 and b['columns']==4 and count<=b['elements']<=256:
            op.update(kind='logical_float_bank',source_first=0,source_count=count,stage=stage)
        elif name=='HulkSM3_VertexConstantTexture' and stage==1 and rs==3 and reg==3 and count==1 and host.get('vertex_constant_texture'):
            op.update(kind='vertex_float_bank_texture',source_count=256,width=256,height=1,format='A32B32G32R32F',device_sampler=260)
        elif name in flags and float_scalar and SCALAR.fullmatch(name):
            f=flags[name];m=SCALAR.fullmatch(name)
            require(int(m[2])==f['bit'] and 0<=f['bit']<32,'flag identity')
            op.update(kind='logical_flag',source=f['source'],bit=f['bit'])
        elif name in dimensions and float_vector:
            d=dimensions[name];require(d['mip']==0 and 0<=d['source_texture_slot']<16,'dimensions identity')
            op.update(kind='texture_dimensions',source_slot=d['source_texture_slot'],mip=0)
        elif name=='HulkSM3_FloatMax' and float_scalar and host.get('float_max_bits')=='0x7f7fffff':
            op.update(kind='literal_f32_bits',bits=0x7f7fffff)
        elif name=='HulkSharedConstants_g_AlphaThreshold' and stage==2 and float_scalar:
            op.update(kind='alpha_threshold',source='original_material_alpha_threshold')
        elif name in ('HulkSharedConstants_g_HalfPixelOffset','gl_HalfPixel') and stage==1 and rs==2 and count==1 and b['class']==1 and b['type']==3 and b['rows']==b['elements']==1 and b['columns'] in (2,4):
            # These are distinct translator parameters. Do not assume they
            # cancel or have the same sign; resolve their source separately.
            op.update(kind='half_pixel',source=name,components=b['columns'])
        elif (m:=SAMPLER.fullmatch(name)) and rs==3 and count==1:
            slot=int(m[2]);require(slot==int(m[3]) and slot<(4 if stage==1 else 16),'sampler source identity')
            op.update(kind='material_texture',source_slot=slot,texture_kind=m[1],device_sampler=reg+(257 if stage==1 else 0))
        else:
            unresolved.append(dict(op,shape=b))
            continue
        ops.append(op)
    return {'operations':ops,'unresolved':unresolved,'host_contract':host,
            'requires_original_material_values':True,'runtime_verified':False}


def build(pack,bank,out):
    modules,pairs=load(pack)
    with Path(bank).open('rb') as f:require(hashlib.file_digest(f,'sha256').hexdigest()==PIN,'wrong consolidated bank')
    with zipfile.ZipFile(bank) as z:
        names=z.namelist()
        require(len(names)==len(set(names)) and z.getinfo('manifest.json').file_size<=96<<20,'bank extent')
        m=json.loads(z.read('manifest.json'))
        require(m['format']=='HulkPC-SM3-consolidated-private-v1' and len(m['programs'])==7791 and len(m['passes'])==2597,'bank manifest')
        expected={(v,None) for _,_,v,_ in pairs}|{(p,a) for _,_,_,p in pairs for a in ('alpha0','alpha1')}
        seen=set();rows={};stats=Counter();unknown=Counter();refs={}
        for row in m['programs']:
            key,var=row['source'],row['variant']
            require((key,var) in expected and (key,var) not in seen,'source identity')
            seen.add((key,var));stage,source=modules[key]
            require(row['spirv_sha256']==sha(source) and row['profile']==PROFILES[stage][0],'source stage')
            name=key+('.'+var if var else '')+'.'+row['profile']+'.bin'
            require(row['file']=='programs/'+name and 12<=z.getinfo(row['file']).file_size<=524288,'program extent')
            data=z.read(row['file']);require(sha(data)==row['bytecode_sha256'],'native program identity')
            reflection=reflect(data,stage);require(reflection==row['native_reflection'],'reflection drift')
            r=recipe(row,reflection);refs[key,var]=reflection
            rows[name]=dict(r,source=key,variant=var,stage=stage,bytecode_sha256=row['bytecode_sha256'])
            for op in r['operations']:stats[op['kind']]+=1
            for op in r['unresolved']:unknown[(row['profile'],op['symbol'],str(op['shape']))]+=1
        require(seen==expected,'incomplete bank')
        expected_passes={(e,o,v+'.vs_3_0.bin',p+'.alpha0.ps_3_0.bin',p+'.alpha1.ps_3_0.bin') for e,o,v,p in pairs}
        actual_passes={(p['effect'],p['ordinal'],p['vs'],p['alpha0'],p['alpha1']) for p in m['passes']}
        require(actual_passes==expected_passes,'pass ownership drift')
        for _,_,v,p in pairs:
            require(all(pair_linkage(refs[v,None],refs[p,a])['declaration_linkage'] for a in ('alpha0','alpha1')),'DCL linkage drift')
        report={'format':'HulkPC-SM3-binding-recipes-v1','programs':rows,'passes':m['passes'],
                'classified_operations':dict(stats),'unresolved':[{'profile':p,'symbol':s,'shape':sh,'count':n} for (p,s,sh),n in sorted(unknown.items())],
                'program_count':len(rows),'pass_count':len(pairs),'material_values_verified':False,
                'runtime_verified':False,'installation_approved':False}
    out=Path(out).resolve();root=Path(__file__).resolve().parents[3]
    require(not out.exists() and out!=root and root not in out.parents,'private new output required')
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        path=Path(tmp)/'recipes.json';path.write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');path.rename(out)
    return {k:v for k,v in report.items() if k not in ('programs','passes')}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('pack','bank','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(build(a.pack,a.bank,a.out)))
