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


def build(pack,cross,fxc,out,report=None,lower=None):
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
                results.append({'effect':r['effect'],'ordinal':r['ordinal'],'mask':r['mask'],'result':info})
        accepted=sum(r['result']['status']=='compiled_candidate' and
                     'reflection_rejected' not in r['result'] for r in results)
        summary={'format':'HulkPC-world-gamma-native-candidate-v1','compiled_and_reflected':accepted,
                 'expected':98,'source_manifest_sha256':MANIFEST if report is None else None,
                 'source_request_sha256':REQUEST_SHA,
                 'cross_sha256':sha(cross.read_bytes()),'fxc_sha256':sha(fxc.read_bytes()),
                 'runtime_verified':False,'installation_approved':False,'results':results}
        if report is not None:
            summary.update(source_report_sha256=REPORT_SHA,source_plan_sha256=PLAN_SHA,
                           lower_sha256=sha(lower.read_bytes()))
        (folder/'report.json').write_text(json.dumps(summary,indent=2)+'\n')
        folder.rename(out)
    return accepted


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('pack','cross','fxc','out','report','lower'):p.add_argument('--'+n,type=Path)
    p.add_argument('--inventory-only',action='store_true')
    a=p.parse_args()
    if a.inventory_only:
        require(a.report is not None,'inventory requires report')
        rows=source_requests(a.report.read_bytes())
        print(json.dumps({'requested':2*len(rows),'requests':rows},indent=2))
    else:
        require(all(getattr(a,n) is not None for n in ('pack','cross','fxc','out')),'compiler inputs required')
        args=vars(a).copy();args.pop('inventory_only')
        n=build(**args);print(f'{n}/98 compiled and reflected; no runtime acceptance')
        raise SystemExit(0 if n==98 else 1)
