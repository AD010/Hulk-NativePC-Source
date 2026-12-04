#!/usr/bin/env python3
"""Compile the saved world gamma specializations (98 PS alpha variants).
Supports the pinned lowered ZIP or the pinned original bank plus owner report.
Private candidate output only; no automatic installation or runtime approval.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import struct
import tempfile
import zipfile

MANIFEST='95279b54c6b57965186ce38cf1a3335ff5e055c1c68ec745a234a79dd7609614'
REPORT_SHA='da128904c959daa680e4395cd72f73dc48ae9e92daa579ca375f0f99f8cc50af'
PLAN_SHA='f30f4fe198a1ed4da0296d4a174cd7b9cfd6a383762da7865fda2086e75070f3'
REQUEST_SHA='5e1c9f7ac25238e0fa98b289dfcf884d1dbdb230002e78928203cc7132a289fe'


def sha(data):
    return hashlib.sha256(data).hexdigest()


def require(ok, message):
    if not ok:
        raise ValueError(message)


def identity(r):
    return tuple(r[k] for k in ('effect','ordinal','stage','mask','source_sha256'))


def validate_requests(rows):
    keys=sorted(identity(r) for r in rows)
    require(len(keys)==len(set(keys))==49 and all(k[2]==2 for k in keys), 'variant census')
    require(sha(json.dumps(keys,separators=(',',':')).encode('ascii'))==REQUEST_SHA,
            'original world gamma request identity')
    return keys


def source_requests(raw):
    require(sha(raw)==REPORT_SHA,'world report SHA mismatch')
    report=json.loads(raw)
    require(report['format']=='HulkPC-source-world-gamma-plan-v1' and
            report['plan_sha256']==PLAN_SHA and report['passes']==41 and
            report['material_pass_rows']==20312,'world report identity')
    routes={}
    for p in report['passes_detail']:
        key=(p['effect'],p['ordinal'])
        require(key not in routes and len(p['source_shader_sha256'])==2,'pass identity')
        masks=[0,0]
        for st,g,s,r in p['sampler_routes']:
            require(st in (1,2) and g in (0,1,2) and s>=0 and
                    0<=r<(4 if st==1 else 16),'sampler extent')
            bit=1<<r
            require(not masks[st-1]&bit,'duplicate sampler register')
            masks[st-1]|=bit
        routes[key]=(p['source_shader_sha256'],masks)
    require(len(routes)==41,'pass census')
    for e,o,st,mask,source in validate_requests(report['variant_requests']):
        require((e,o) in routes,'unknown pass')
        names,masks=routes[e,o]
        require(source==names[st-1] and mask>0 and not mask&~masks[st-1],
                'source sampler mask mismatch')
    return sorted(report['variant_requests'],key=identity)


def load_prepared(pack):
    from compile_sm3_spirv import spirv_stage
    with zipfile.ZipFile(pack) as z:
        manifest=z.read('report.json')
        require(sha(manifest)==MANIFEST,'source specialization manifest identity')
        rows=json.loads(manifest)['variants']
        validate_requests(rows)
        require(len(set(z.namelist()))==len(z.namelist())==50,'variant ZIP inventory')
        jobs=[]
        seen=set()
        for r in rows:
            key=r['source_sha256'];mask=r['mask']
            name=f'{key}.{mask:04x}.ps.spv'
            require(r['file']==name and name not in seen,'variant identity')
            seen.add(name)
            info=z.getinfo(name)
            require(info.file_size==r['spirv_bytes'] and info.file_size<=8*1024*1024,'source extent')
            code=z.read(name)
            require(sha(code)==r['spirv_sha256'],'source digest')
            spirv_stage(code,2)
            jobs.append((r,code,None))
    return jobs


def load_source(pack,report,lower):
    from compile_sm3_spirv import load,spirv_stage
    rows=source_requests(report.read_bytes())
    modules,pairs=load(pack)
    ledger={(e,o):(vs,ps) for e,o,vs,ps in pairs}
    for e,o,st,mask,key in map(identity,rows):
        require((e,o) in ledger and ledger[e,o][st-1]==key and modules[key][0]==st,
                'authenticated shader pair mismatch')
    jobs=[]
    for r in rows:
        e,o,st,mask,key=identity(r)
        original=modules[key][1]
        try:
            with tempfile.TemporaryDirectory() as tmp:
                a=Path(tmp)/'original.spv';b=Path(tmp)/'gamma.spv'
                a.write_bytes(original)
                subprocess.run([str(lower),str(a),hex(mask),str(b)],check=True,timeout=60)
                code=b.read_bytes()
            spirv_stage(code,st)
            require(code!=original,'no gamma lowering')
            jobs.append((r,code,None))
        except (OSError,ValueError,subprocess.SubprocessError) as exc:
            jobs.append((r,None,type(exc).__name__))
    return jobs


def load_base_vertices(root, rows):
    """Read only the exact pinned base ABI and the VS required by each PS.
    A matching effect ordinal alone does not prove program identity.
    """
    from stage_sm3_runtime_bank import ABI_SHA, parse_abi
    from compile_sm3_spirv import check_native
    from sm3_native_reflection import reflect
    data=(root/'HSM3ABI1.bin').read_bytes()
    require(len(data)==1162204 and sha(data)==ABI_SHA,'base native ABI identity')
    programs,_=parse_abi(data)
    start=24+80*len(programs)
    pairs={(e,o):(v,a,b) for e,o,v,a,b in struct.iter_unpack('<5I',data[start:start+20*2597])}
    vertices={}
    for r in rows:
        e,o,stage,mask,source=identity(r)
        require((e,o) in pairs and stage==2,'base pair identity')
        v,a,b=pairs[e,o]
        require(programs[a][0]==programs[b][0]==source,'base PS source identity')
        if (e,o) in vertices:
            continue
        vs, digest, st, variant, name=programs[v]
        require(st==1 and variant==0,'base VS stage')
        code=(root/'programs'/name).read_bytes()
        require(sha(code)==digest,'base VS digest')
        check_native(code,1)
        vertices[e,o]=dict(source=vs,bytecode_sha256=digest,reflection=reflect(code,1))
    return vertices


def variant_bindings(row, info, native, base=None):
    """Classify the actual specialized bytecode; never reuse base PS registers."""
    from sm3_native_reflection import reflect, pair_linkage
    from sm3_binding_recipes import recipe
    e,o,stage,mask,source=identity(row)
    require(stage==2 and info['source']==source and info['profile']=='ps_3_0' and
            info['variant'] in ('alpha0','alpha1'),'specialized program identity')
    reflection=reflect(native,2)
    require(reflection==info['native_reflection'],'specialized reflection drift')
    binding=recipe(info,reflection)
    require(not binding['unresolved'],'unresolved specialized binding')
    samplers={op['source_slot'] for op in binding['operations'] if op['kind']=='material_texture'}
    require(all(0<=s<16 for s in samplers),'specialized sampler extent')
    observed=sum(1<<s for s in samplers)
    require(mask>0 and not mask&~observed,'gamma sampler not present in native recipe')
    linked=None
    if base is not None:
        linked=pair_linkage(base['reflection'],reflection)
        require(linked['declaration_linkage'],'specialized VS/PS linkage')
    return dict(binding_recipe=binding,source_sampler_mask=observed,
                base_vs_sha256=base['bytecode_sha256'] if base is not None else None,
                declaration_linkage=linked, runtime_verified=False)


def build(pack,cross,fxc,out,report=None,lower=None,base_native=None):
    from compile_sm3_spirv import compile_one,check_native
    pack,cross,fxc,out=map(lambda p:Path(p).resolve(),(pack,cross,fxc,out))
    root=Path(__file__).resolve().parents[3]
    require((report is None)==(lower is None),'source mode requires report and lower together')
    inputs=[pack,cross,fxc]
    if report is not None:
        report,lower=map(lambda p:Path(p).resolve(),(report,lower))
        inputs.extend((report,lower))
    require(not out.exists() and out!=root and root not in out.parents and
            all(p.is_file() and out not in p.parents for p in inputs),'private new output and toolchain required')
    jobs=load_prepared(pack) if report is None else load_source(pack,report,lower)
    base={} if base_native is None else load_base_vertices(Path(base_native).resolve(),[r for r,_,_ in jobs])
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        folder=Path(tmp)/'candidate';folder.mkdir()
        results=[]
        for r,code,error in jobs:
            dest=folder/f"{r['source_sha256']}.{r['mask']:04x}"
            dest.mkdir()
            for alpha in ('alpha0','alpha1'):
                if error:
                    info={'status':'lower_rejected','reason':error,'source':r['source_sha256'],'variant':alpha}
                else:
                    info=compile_one(r['source_sha256'],(2,code),cross,fxc,dest,alpha,True)
                    if info['status']=='compiled_candidate' and 'reflection_rejected' not in info:
                        binary=dest/f"{r['source_sha256']}.{alpha}.ps_3_0.bin"
                        native=binary.read_bytes()
                        check_native(native,2)
                        require(sha(native)==info['bytecode_sha256'] and len(native)==info['bytes'],
                                'compiled bytecode identity')
                        try:
                            info['specialized_bindings']=variant_bindings(r,info,native,base.get((r['effect'],r['ordinal'])))
                        except (ValueError,KeyError,struct.error,UnicodeError) as exc:
                            info['binding_rejected']=str(exc)
                results.append({'effect':r['effect'],'ordinal':r['ordinal'],'mask':r['mask'],'result':info})
        accepted=sum(r['result']['status']=='compiled_candidate' and
                     'reflection_rejected' not in r['result'] for r in results)
        bound=sum('specialized_bindings' in r['result'] for r in results)
        linked=sum(r['result'].get('specialized_bindings',{}).get('declaration_linkage') is not None for r in results)
        summary={'format':'HulkPC-world-gamma-native-candidate-v1','compiled_and_reflected':accepted,
                 'bindings_classified':bound,'base_pairs_linked':linked,
                 'expected':98,'source_manifest_sha256':MANIFEST if report is None else None,
                 'source_request_sha256':REQUEST_SHA,
                 'cross_sha256':sha(cross.read_bytes()),'fxc_sha256':sha(fxc.read_bytes()),
                 'runtime_verified':False,'installation_approved':False,'results':results}
        if report is not None:
            summary.update(source_report_sha256=REPORT_SHA,source_plan_sha256=PLAN_SHA,
                           lower_sha256=sha(lower.read_bytes()))
        (folder/'report.json').write_text(json.dumps(summary,indent=2)+'\n')
        folder.rename(out)
    return bound if base_native is None else linked


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('pack','cross','fxc','out','report','lower','base-native'):p.add_argument('--'+n,type=Path)
    p.add_argument('--inventory-only',action='store_true')
    a=p.parse_args()
    if a.inventory_only:
        require(a.report is not None,'inventory requires report')
        rows=source_requests(a.report.read_bytes())
        print(json.dumps({'requested':2*len(rows),'requests':rows},indent=2))
    else:
        require(all(getattr(a,n) is not None for n in ('pack','cross','fxc','out')),'compiler inputs required')
        args=vars(a).copy();args.pop('inventory_only')
        n=build(**args);print(f'{n}/98 specialized bindings classified (and linked if base supplied); no runtime acceptance')
        raise SystemExit(0 if n==98 else 1)
