#!/usr/bin/env python3
"""Compile an explicitly selected original shader with an authenticated gamma mask.
The mask is a source fetch-slot mask, NOT a material texture ordinal mask.
No automatic gameplay activation. FXC/spirv-cross are required.
"""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

from compile_sm3_spirv import load, compile_one, require, sha, spirv_stage

def prepare(pack, lower, cross, fxc, out, effect, ordinal, stage, mask, alpha):
    out=Path(out).resolve()
    root=Path(__file__).resolve().parents[3]
    require(not out.exists() and root not in out.parents and out!=root,'private new output required')
    require(stage in (1,2) and 0<mask<=0xffff and
            ((stage==1 and alpha is None and mask<=15) or (stage==2 and alpha in (0,1))),
            'explicit stage, fetch mask and pixel alpha required')
    lower,cross,fxc=map(lambda p:Path(p).resolve(),(lower,cross,fxc))
    require(all(p.is_file() for p in (lower,cross,fxc)),'compiler executables required')
    modules,pairs=load(pack)
    pair=next((p for p in pairs if p[:2]==(effect,ordinal)),None)
    require(pair is not None,'unknown original effect/ordinal')
    key=pair[stage+1]
    source_stage,source=modules[key]
    require(source_stage==stage,'source stage')
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        t=Path(tmp)
        a=t/'original.spv';b=t/'gamma.spv';a.write_bytes(source)
        subprocess.run([str(lower),str(a),hex(mask),str(b)],check=True,timeout=60)
        code=b.read_bytes()
        spirv_stage(code,stage)
        require(code!=source,'no gamma lowering')
        candidate=t/'candidate';candidate.mkdir()
        result=compile_one(key,(stage,code),cross,fxc,candidate,
                           None if stage==1 else 'alpha'+str(alpha),True)
        report={'format':'HulkPC-SM3-explicit-gamma-variant-v1',
                'effect':effect,'ordinal':ordinal,'stage':stage,'source':key,
                'original_spirv_sha256':sha(source),'gamma_spirv_sha256':sha(code),
                'source_fetch_mask':mask,'alpha':alpha,
                'lower_executable_sha256':sha(lower.read_bytes()),
                'requires_live_resource_identity':True,'requires_srgb_sampler_disabled':True,
                'runtime_verified':False,'installation_approved':False,
                'compiler_result':result}
        (candidate/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
        candidate.rename(out)
    return report

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('pack','lower','cross','fxc','out'):
        p.add_argument('--'+name,type=Path,required=True)
    for name in ('effect','ordinal','stage','mask'):
        p.add_argument('--'+name,type=lambda s:int(s,0),required=True)
    p.add_argument('--alpha',type=int,choices=(0,1))
    report=prepare(**vars(p.parse_args()))
    print(json.dumps(report,indent=2))
    raise SystemExit(0 if report['compiler_result']['status']=='compiled_candidate' and 'reflection_rejected' not in report['compiler_result'] else 1)
