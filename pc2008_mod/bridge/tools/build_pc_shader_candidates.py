#!/usr/bin/env python3
"""Build isolated D3D9 candidates from the five exact original PC/Xenos pairs.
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
    for pos in range(8,len(arc)-4):
        if arc[pos:pos+4]!=b'CTAB':continue
        start=pos-8;v,c=struct.unpack_from('<II',arc,start)
        if v!=0xffff0200 or c&65535!=65534:continue
        at=start+4
        while at+4<=len(arc):
            t=struct.unpack_from('<I',arc,at)[0];op=t&65535
            at+=4*(1+((t>>16)&32767 if op==65534 else (t>>24)&15))
            if at>len(arc):raise ValueError('invalid PC shader extent')
            if t==65535:
                raw=arc[start:at];pc[sha(raw)]=raw;break
        else:raise ValueError('missing PC shader END')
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

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('pc-archive','bank','out'):p.add_argument('--'+n,type=Path,required=True)
    for n in ('xenosrecomp','common','fxc'):p.add_argument('--'+n,type=Path)
    p.add_argument('--extract-only',action='store_true')
    p.add_argument('--hlsl-only',action='store_true',help='export adapted candidates without FXC; not runtime-approved')
    a=p.parse_args();out=a.out.resolve();repo=Path(__file__).resolve().parents[3]
    if out==repo or repo in out.parents:p.error('private output outside repository')
    if a.extract_only and a.hlsl_only:p.error('choose one extraction mode')
    if not a.extract_only and not all((a.xenosrecomp,a.common)):p.error('translator and common header required')
    if not (a.extract_only or a.hlsl_only) and not a.fxc:p.error('FXC required for binary candidates')
    rows=list(extract(a.pc_archive.read_bytes(),a.bank));out.mkdir(parents=True,exist_ok=True)
    report=[]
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
                    except (ValueError,OSError,subprocess.SubprocessError) as exc:
                        item[profile]={'status':'rejected','reason':str(exc)[:240]}
                item['status']='attempted'
        except (ValueError,OSError,subprocess.SubprocessError) as exc:
            item['status']='translation_failed';item['reason']=type(exc).__name__
    (out/'candidate_report.json').write_text(json.dumps({'pairs':report,'runtime_verified':False,'installed':0},indent=2)+'\n',encoding='utf-8')
    print('Verified',len(rows),'private source pairs; no automatic installation')
    if a.hlsl_only:return 0 if all(i.get('hlsl')=='adapted_candidate' for i in report) else 1
    return 0 if a.extract_only or all(any(i.get(k,{}).get('status')=='compiled' for k in ('original','sm3')) for i in report) else 1

if __name__=='__main__':raise SystemExit(main())
