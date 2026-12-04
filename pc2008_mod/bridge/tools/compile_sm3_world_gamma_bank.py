#!/usr/bin/env python3
"""Compile only the 49 saved source gamma specializations (98 PS alpha variants).
The owner-only source ZIP is never published with this tool. Output retains
strict reflection and original source identity; no activation of a game hook.
"""
import argparse
from pathlib import Path
import json
import tempfile
import zipfile
from compile_sm3_spirv import compile_one, require, sha, spirv_stage

MANIFEST='95279b54c6b57965186ce38cf1a3335ff5e055c1c68ec745a234a79dd7609614'
def build(pack,cross,fxc,out):
    pack,cross,fxc,out=map(lambda p:Path(p).resolve(),(pack,cross,fxc,out))
    root=Path(__file__).resolve().parents[3]
    require(not out.exists() and out!=root and root not in out.parents and
            all(p.is_file() for p in (pack,cross,fxc)),'private new output and toolchain required')
    with zipfile.ZipFile(pack) as z:
        manifest=z.read('report.json')
        require(sha(manifest)==MANIFEST,'source specialization manifest identity')
        data=json.loads(manifest)
        rows=data['variants']
        require(len(rows)==49 and len(set(z.namelist()))==len(z.namelist())==50,'variant inventory')
        jobs=[]
        seen=set()
        for r in rows:
            key=r['source_sha256'];mask=r['mask']
            name=f'{key}.{mask:04x}.ps.spv'
            require(r['stage']==2 and r['file']==name and name not in seen,'variant identity')
            seen.add(name)
            info=z.getinfo(name)
            require(info.file_size==r['spirv_bytes'] and info.file_size<=8*1024*1024,'source extent')
            code=z.read(name)
            require(sha(code)==r['spirv_sha256'],'source digest')
            spirv_stage(code,2)
            jobs.append((r,code))
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        folder=Path(tmp)/'candidate';folder.mkdir()
        results=[]
        for r,code in jobs:
            dest=folder/f"{r['source_sha256']}.{r['mask']:04x}"
            dest.mkdir()
            for alpha in ('alpha0','alpha1'):
                info=compile_one(r['source_sha256'],(2,code),cross,fxc,dest,alpha,True)
                results.append({'effect':r['effect'],'ordinal':r['ordinal'],'mask':r['mask'],'result':info})
        accepted=sum(r['result']['status']=='compiled_candidate' and
                     'reflection_rejected' not in r['result'] for r in results)
        report={'format':'HulkPC-world-gamma-native-candidate-v1','compiled_and_reflected':accepted,
                'expected':98,'source_manifest_sha256':MANIFEST,
                'cross_sha256':sha(cross.read_bytes()),'fxc_sha256':sha(fxc.read_bytes()),
                'runtime_verified':False,'installation_approved':False,'results':results}
        (folder/'report.json').write_text(json.dumps(report,indent=2)+'\n')
        folder.rename(out)
    return accepted
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('pack','cross','fxc','out'):p.add_argument('--'+n,type=Path,required=True)
    a=p.parse_args();n=build(**vars(a));print(f'{n}/98 compiled and reflected; no runtime acceptance')
    raise SystemExit(0 if n==98 else 1)
