#!/usr/bin/env python3
"""Build the two pinned Hulk tool forks, discover FXC, optionally export HLSL."""
import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

PINS = {
    'XenosRecomp':'ad4c2f99db8674f30b955202afbe843d2fe1e0f0',
    'XenonRecomp':'ea2934f14a3f74587b84abde17b834c0ba64fd42',
}

def run(args):
    subprocess.run([str(a) for a in args],check=True)

def output(args):
    return subprocess.check_output([str(a) for a in args],text=True).strip()

def build(name, work, generator):
    pin=PINS[name]
    src=work/(name+'-'+pin[:12])
    if not src.exists():
        run(['git','clone','--no-checkout','https://github.com/AD010/'+name+'.git',src])
        run(['git','-C',src,'checkout','--detach',pin])
    elif output(['git','-C',src,'rev-parse','HEAD'])!=pin:
        raise ValueError('Unexpected checkout: '+str(src))
    if output(['git','-C',src,'status','--porcelain','--untracked-files=no']):
        raise ValueError('Modified tool checkout: '+str(src))
    run(['git','-C',src,'submodule','update','--init','--recursive'])
    dest=work/(name+'-build-'+pin[:12])
    args=['cmake','-S',src,'-B',dest,'-G',generator,'-A','x64','-T','ClangCL']
    if name=='XenosRecomp':args+=['-DXENOS_RECOMP_DXIL=OFF']
    run(args)
    run(['cmake','--build',dest,'--config','Release','--target',name,'--parallel','4'])
    candidates=list(dest.rglob(name+'.exe'))
    candidates=[p for p in candidates if p.parent.name=='Release']
    if len(candidates)!=1:raise ValueError('Expected unique Release executable: '+name)
    return candidates[0],src

def find_fxc():
    path=shutil.which('fxc.exe')
    if path:return Path(path)
    root=Path(os.environ.get('ProgramFiles(x86)',r'C:\Program Files (x86)'))/'Windows Kits'/'10'/'bin'
    return next(iter(sorted(root.glob('*/x64/fxc.exe'),reverse=True)),None)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--work',type=Path,required=True)
    p.add_argument('--generator',default='Visual Studio 17 2022')
    p.add_argument('--bank',type=Path)
    p.add_argument('--limit',type=int,default=0)
    a=p.parse_args()
    if os.name!='nt':p.error('Windows build environment required')
    work=a.work.resolve();repo=Path(__file__).resolve().parents[3]
    if work==repo or repo in work.parents:p.error('private work outside source repository')
    work.mkdir(parents=True,exist_ok=True)
    xenos,src=build('XenosRecomp',work,a.generator)
    xenon,_=build('XenonRecomp',work,a.generator)
    common=src/'XenosRecomp'/'shader_common.h'
    fxc=find_fxc()
    if not fxc:raise ValueError('FXC missing: install Windows SDK')
    probe=work/'fxc_probe.hlsl'
    probe.write_text('float4 main(float4 c : COLOR0) : COLOR0 { return c; }\n',encoding='ascii')
    for profile in ('ps_2_0','ps_3_0'):
        run([fxc,'/nologo','/T',profile,'/E','main','/Fo',work/(profile+'.bin'),probe])
    (work/'tools.json').write_text(json.dumps({'pins':PINS,'xenosrecomp':str(xenos),'xenonrecomp':str(xenon),'common':str(common),'fxc':str(fxc)},indent=2),encoding='utf-8')
    if a.bank:
        run([sys.executable,Path(__file__).with_name('batch_shader_bank.py'),'--bank',a.bank,'--xenosrecomp',xenos,'--common',common,'--out',work/'HLSL','--limit',a.limit])
if __name__=='__main__':main()
