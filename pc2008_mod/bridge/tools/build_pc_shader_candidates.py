#!/usr/bin/env python3
"""Build isolated D3D9 candidates from the five exact original PC/Xenos pairs.
Optional explicit staging of same-profile compiled runtime candidates.
No automatic installation: matching CTAB does not prove live pass equivalence.
"""
import argparse
import hashlib
import json
import struct
import subprocess
import tempfile
import zipfile
from pathlib import Path
from d3d9_programs import scan_programs

PC_SHA='6ff289280581ac91ad4db3e702197afb7e78f38fb1869e3a7adc52d19e692396'
XBOX_SHA='c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd'
PAIRS=(
 ('ScreenRect',0x4fd7b844,'8f68f0524742d1a07dcf7aa8ed4f029d40aa36219db4b07f51d148dba40b2032','96fb263a163fb14c51a502c776fef12db2a0e13e89a1b0c08f9ee2fa1d85a2ca'),
 ('TexturedRect',0x9da7a534,'23a115b4b170b491240e2bff65f501b3d0f4632e58118140ba4b4a1022012852','88f6a503ac8d01b5b64aa8f4701063f6f3d6ddbf5b0e99891f1b7acc484289f8'),
 ('Renderer',0x37aa3dd0,'9fb5c13d7bbf61c7965ab8fc31f259838cbb89fd9806532ed0167324f55b6ce8','6138600cef66bfa50d35cc62758cc6ea01961ae8ae845da5636169c47ec3f70a'),
 ('Font',0xe601e566,'25a7c75540ca1f02303b9d251dcc8b9fdeec89a8fe461a9d981081edac6380ab','2f3505b3328cdee6fc59c05f2727173d57a8d75fe56a01b576255b02e46c4768'),
 ('crimoviedecode',0x1fa58ae4,'0d0a9feabc13826421a379048ab397326fe7f8c5b9828f8713c65cd6ff3e3544','8dcc629095897ddeb3d880f85b1dc860ed8f6e6fb6a9a4ce208214d33e1c01b9'),
)

def sha(data):return hashlib.sha256(data).hexdigest()

def extract(arc,bank):
    if sha(arc)!=PC_SHA:raise ValueError('unexpected original PC SHADEREF')
    pc={}
    for start,end,version in scan_programs(arc):
        if version==0xffff0200:
            raw=arc[start:end]
            pc[sha(raw)]=raw
    with zipfile.ZipFile(bank) as z:
        m=json.loads(z.read('manifest.json'))
        if m['archive_sha256']!=XBOX_SHA:raise ValueError('wrong source bank')
        for name,effect,p,x in PAIRS:
            rows=[r for r in m['shader_containers'] if r['effect']==effect and r['stage']=='PS']
            if len(rows)!=1 or rows[0]['sha256']!=x:raise ValueError('ambiguous original Xbox effect')
            row=rows[0];info=z.getinfo('Xenos/'+x+'.xenos.bin')
            if not 36<=info.file_size<=8<<20 or info.file_size!=row['bytes']:raise ValueError('invalid source extent')
            raw=z.read(info)
            if sha(raw)!=x or p not in pc:raise ValueError('original shader identity mismatch')
            yield name,p,x,pc[p],raw

def stage_runtime_candidates(output, selected, compiled):
    """Publish a private experimental ASI cache only after every selected
    shader has compiled in its original profile and retained its ABI.

    compiled maps effect names to (original bytes, normalized bytes).
    Callers must independently authenticate the original source pair.
    """
    from port_xenos_ps import normalize
    selected=list(selected)
    if not selected or len(set(selected))!=len(selected):
        raise ValueError('select distinct runtime candidate effects')
    if output.exists():
        raise ValueError('runtime candidate output already exists')
    files={}
    for name in selected:
        if name not in compiled:
            raise ValueError('missing original-profile compiled shader: '+name)
        original,code=compiled[name]
        if code==original or normalize(original,code)!=code:
            raise ValueError('not a distinct normalized original-profile shader: '+name)
        key='PS_'+sha(original)+'.bin'
        if key in files:
            if files[key][0]!=code:
                raise ValueError('conflicting original shader identity: '+name)
            files[key][1].append(name)
        else:
            files[key]=(code,[name])
    output.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.shader-runtime-',dir=output.parent) as temp:
        root=Path(temp)/'complete'
        shader_dir=root/'HulkBridge'/'shaders'
        shader_dir.mkdir(parents=True)
        rows=[]
        for name,(code,effects) in sorted(files.items()):
            (shader_dir/name).write_bytes(code)
            rows.append({'path':'HulkBridge/shaders/'+name,
                'effects':effects,'sha256':sha(code),'bytes':len(code)})
        (root/'runtime_candidate.json').write_text(json.dumps({
            'format':'HulkPC-D3D9-experimental-v1','files':rows,
            'same_profile_and_abi':True,'live_game_verified':False,
            'installed':False},indent=2)+'\n',encoding='utf-8')
        if output.exists():raise ValueError('runtime candidate output already exists')
        root.rename(output)
    return rows

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('pc-archive','bank','out'):p.add_argument('--'+n,type=Path,required=True)
    for n in ('xenosrecomp','common','fxc'):p.add_argument('--'+n,type=Path)
    p.add_argument('--extract-only',action='store_true')
    p.add_argument('--hlsl-only',action='store_true',help='export adapted candidates without FXC; not runtime-approved')
    p.add_argument('--runtime-effect',action='append',choices=[r[0] for r in PAIRS],
                   help='stage explicitly selected original-profile compiled shaders for experimental ASI use')
    a=p.parse_args();out=a.out.resolve();repo=Path(__file__).resolve().parents[3]
    if out==repo or repo in out.parents:p.error('private output outside repository')
    if a.extract_only and a.hlsl_only:p.error('choose one extraction mode')
    if a.runtime_effect and (a.extract_only or a.hlsl_only):p.error('runtime staging requires FXC binaries')
    if a.runtime_effect and len(set(a.runtime_effect))!=len(a.runtime_effect):p.error('duplicate runtime effect selection')
    if a.runtime_effect and (out/'runtime_candidate').exists():p.error('runtime candidate output already exists')
    if not a.extract_only and not all((a.xenosrecomp,a.common)):p.error('translator and common header required')
    if not (a.extract_only or a.hlsl_only) and not a.fxc:p.error('FXC required for binary candidates')
    rows=list(extract(a.pc_archive.read_bytes(),a.bank));out.mkdir(parents=True,exist_ok=True)
    report=[]; runtime_compiled={}
    for name,p,x,pc,xb in rows:
        item={'effect':name,'pc_sha256':p,'xbox_sha256':x,'status':'extracted'};report.append(item)
        if a.extract_only:continue
        from port_xenos_ps import compile_shader, lower
        try:
            with tempfile.TemporaryDirectory(dir=out,prefix='.candidate-') as work:
                w=Path(work);source=w/'input.bin';hlsl=w/'generated.hlsl';source.write_bytes(xb)
                subprocess.run([str(a.xenosrecomp.resolve()),'--hulk-hlsl',str(source),str(hlsl),str(a.common.resolve())],check=True,timeout=60,capture_output=True)
                generated=hlsl.read_text(encoding='utf-8')
                # Stage the adapted same-profile source separately. It is not
                # an approved runtime replacement until its compile contract passes.
                try:
                    adapted=lower(generated,pc,xb)
                    stage=out/'hlsl_candidates';stage.mkdir(exist_ok=True)
                    tmp=w/'adapted.hlsl';tmp.write_text(adapted,encoding='utf-8')
                    tmp.replace(stage/('PS_'+p+'.hlsl'))
                    item['hlsl']='adapted_candidate'
                except ValueError as exc:
                    item['hlsl']='rejected';item['hlsl_reason']=str(exc)[:240]
                if a.hlsl_only:
                    item['status']='attempted'
                    continue
                for sm3 in (False,True):
                    profile='sm3' if sm3 else 'original'
                    try:
                        code=compile_shader(a.fxc,generated,pc,xb,probe_sm3=sm3)
                        dest=out/(name+'_'+p+'.'+profile+'.candidate')
                        tmp=w/(profile+'.tmp');tmp.write_bytes(code);tmp.replace(dest)
                        item[profile]={'status':'compiled','sha256':sha(code)}
                        if not sm3 and a.runtime_effect and name in a.runtime_effect:
                            runtime_compiled[name]=(pc,code)
                    except (ValueError,OSError,subprocess.SubprocessError) as exc:
                        item[profile]={'status':'rejected','reason':str(exc)[:240]}
                item['status']='attempted'
        except (ValueError,OSError,subprocess.SubprocessError) as exc:
            item['status']='translation_failed';item['reason']=type(exc).__name__
    runtime={'status':'not_requested'}
    if a.runtime_effect:
        try:
            files=stage_runtime_candidates(out/'runtime_candidate',a.runtime_effect,runtime_compiled)
            runtime={'status':'staged','files':files}
        except (ValueError,OSError) as exc:
            runtime={'status':'rejected','reason':str(exc)[:240]}
    (out/'candidate_report.json').write_text(json.dumps({'pairs':report,'runtime_candidate':runtime,
        'runtime_verified':False,'installed':0},indent=2)+'\n',encoding='utf-8')
    print('Verified',len(rows),'private source pairs; no automatic installation')
    if a.runtime_effect:return 0 if runtime['status']=='staged' else 1
    if a.hlsl_only:return 0 if all(i.get('hlsl')=='adapted_candidate' for i in report) else 1
    # SM3 probes are research only and cannot satisfy the native SM2 cache.
    return 0 if a.extract_only or all(i.get('original',{}).get('status')=='compiled' for i in report) else 1

if __name__=='__main__':raise SystemExit(main())
