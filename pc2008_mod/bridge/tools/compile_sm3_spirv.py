#!/usr/bin/env python3
"""Private SM3 compiler experiment from the existing authenticated Vulkan bank.
Neither compiler success nor a complete VS/PS pair establishes the PC EoR ABI.
Never installs or publishes game resources. Output is private research only.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import zipfile

BANK = 'eor_offline/hulk_shader_bank.bin'
LEDGER = 'eor_offline/HEORMAT2.bin'
PINS = {
    BANK: (32662388, '994cda2e7027b158de579476657354338a706e0b3fbe61414a2c69b13112ac20'),
    LEDGER: (187000, 'a0ca20fce21a1eb9a5159a40205e0d7f92c970fdf7506a0834432e2d4e20b03d'),
}
PROFILES = {1: ('vs_3_0', 0xfffe0300), 2: ('ps_3_0', 0xffff0300)}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def spirv_stage(code, stage):
    require(len(code) >= 20 and len(code) % 4 == 0, 'SPIR-V length')
    words = struct.unpack('<%dI' % (len(code)//4), code)
    require(words[0] == 0x07230203 and words[4] == 0 and 0 < words[3] <= 1000000,
            'SPIR-V header')
    entries = []
    at = 5
    while at < len(words):
        n, op = words[at] >> 16, words[at] & 65535
        require(n and at+n <= len(words), 'SPIR-V instruction extent')
        if op == 15:
            require(n >= 5 and words[at+3:at+5] == (0x6e69616d, 0), 'SPIR-V entry name')
            entries.append(words[at+1])
        at += n
    require(entries == [0 if stage == 1 else 4], 'SPIR-V stage mismatch')


def load(pack):
    with zipfile.ZipFile(pack) as z:
        require(len(z.namelist()) == len(set(z.namelist())), 'duplicate ZIP member')
        values = {}
        for name, (size, digest) in PINS.items():
            require(z.getinfo(name).file_size == size, 'bank size')
            value = z.read(name)
            require(sha(value) == digest, 'bank SHA mismatch')
            values[name] = value
    d, ledger = values[BANK], values[LEDGER]
    require(d[:8] == b'HEORSPV1' and struct.unpack_from('<II', d, 8) == (5194, 5194), 'bank count')
    at, modules = 16, {}
    for _ in range(5194):
        require(at+40 <= len(d), 'truncated bank record')
        key = d[at:at+32].hex()
        stage, words = struct.unpack_from('<II', d, at+32)
        at += 40
        require(key not in modules and stage in PROFILES and 5 <= words <= (8<<20)//4 and
                at+4*words <= len(d), 'bank record bounds')
        code = d[at:at+4*words]
        spirv_stage(code, stage)
        modules[key] = (stage, code)
        at += 4*words
    require(at == len(d), 'bank tail')
    require(ledger[:8] == b'HEORMAT2' and struct.unpack_from('<II', ledger, 8) == (2597, 2) and
            len(ledger) == 16+72*2597, 'pair ledger header')
    pairs, seen, used = [], set(), set()
    for at in range(16, len(ledger), 72):
        effect, ordinal = struct.unpack_from('<II', ledger, at)
        vs, ps = ledger[at+8:at+40].hex(), ledger[at+40:at+72].hex()
        require((effect, ordinal) not in seen and vs in modules and ps in modules and
                modules[vs][0] == 1 and modules[ps][0] == 2, 'pair identity/stage')
        seen.add((effect, ordinal)); used.update((vs, ps))
        pairs.append((effect, ordinal, vs, ps))
    require(used == set(modules), 'incomplete source pair coverage')
    return modules, pairs


def check_native(code, stage):
    require(12 <= len(code) <= 524288 and len(code)%4 == 0, 'native program extent')
    w = struct.unpack('<%dI' % (len(code)//4), code)
    require(w[0] == PROFILES[stage][1], 'wrong native shader profile')
    at = 1
    while at < len(w):
        token = w[at]; op = token & 65535
        if op == 65535:
            require(token == 65535 and at == len(w)-1, 'invalid native END')
            return
        n = (token >> 16)&32767 if op == 65534 else (token >> 24)&15
        require(not token&0x80000000 and (op != 65534 or n) and at+1+n <= len(w), 'native token extent')
        at += 1+n
    raise ValueError('missing native END')


def compile_one(key, row, cross, fxc, out, variant=None, legacy_inputs=False):
    stage, code = row
    profile = PROFILES[stage][0]
    info = {'source':key, 'profile':profile, 'spirv_sha256':sha(code), 'variant':variant}
    stem = key if variant is None else key+'.'+variant
    try:
        if variant is not None:
            from sm3_alpha_variants import specialize_alpha
            code = specialize_alpha(code, variant=='alpha1')
            info['variant_spirv_sha256'] = sha(code)
        with tempfile.TemporaryDirectory(prefix='.sm3-', dir=out) as temp:
            t = Path(temp); src=t/'source.spv'; hlsl=t/'source.hlsl'; dst=t/'native.bin'
            src.write_bytes(code)
            for phase, command, target in (
                ('cross', [str(cross),str(src),'--hlsl','--shader-model','30','--entry','main','--output',str(hlsl)], hlsl),
                ('fxc', [str(fxc),'/nologo','/T',profile,'/E','main','/Fo',str(dst),str(hlsl)], dst),
            ):
                p = subprocess.run(command, capture_output=True, timeout=60)
                if phase=='fxc' and legacy_inputs and stage==2 and p.returncode and b'X4579' in p.stdout+p.stderr:
                    from sm3_legacy_inputs import lower_pixel_queries
                    contract=info['host_contract']
                    adapted=lower_pixel_queries(hlsl.read_text(encoding='utf-8'),contract,True)
                    if contract['float_max_bits']:
                        hlsl.write_text(adapted,encoding='utf-8')
                        dst.unlink(missing_ok=True)
                        p=subprocess.run(command,capture_output=True,timeout=60)
                        info['finite_bound_retry']=True
                if phase=='fxc' and legacy_inputs and stage==2 and p.returncode:
                    from sm3_pixel_control_flow import lower_cube_index, lower_dispatch_switch
                    from sm3_acyclic_dispatch import lower_acyclic_dispatch
                    for diagnostic, transform, key in (
                        (b'X3548',lower_cube_index,'cube_index_rewrites'),
                        (b'X3708',lower_acyclic_dispatch,'acyclic_dispatch_edges'),
                        (b'X3708',lower_dispatch_switch,'dispatch_rewrites')):
                        if p.returncode and diagnostic in p.stdout+p.stderr:
                            adapted,count=transform(hlsl.read_text(encoding='utf-8'))
                            if count:
                                hlsl.write_text(adapted,encoding='utf-8')
                                dst.unlink(missing_ok=True)
                                p=subprocess.run(command,capture_output=True,timeout=60)
                                info[key]=count
                if p.returncode or not target.is_file():
                    # Diagnostics may contain shader source; keep them private.
                    (out/(stem+'.'+phase+'.log')).write_bytes((p.stdout+p.stderr)[:65536])
                    if phase=='fxc' and hlsl.is_file():
                        (out/(stem+'.rejected.hlsl')).write_bytes(hlsl.read_bytes())
                    return dict(info,status=phase+'_rejected',returncode=p.returncode)
                if phase=='cross' and legacy_inputs:
                    from sm3_legacy_inputs import lower
                    adapted, contract = lower(hlsl.read_text(encoding='utf-8'), stage)
                    info['host_contract'] = contract
                    hlsl.write_text(adapted, encoding='utf-8')
            native = dst.read_bytes()
            check_native(native, stage)
            from sm3_native_reflection import reflect
            if legacy_inputs and stage==1:
                try:
                    reflect(native,stage)
                except ValueError as exc:
                    if str(exc).startswith('CTAB register extent: stage=1 set=2'):
                        from sm3_vertex_bank_texture import lower_bank_texture
                        adapted,count=lower_bank_texture(hlsl.read_text(encoding='utf-8'))
                        if count:
                            hlsl.write_text(adapted,encoding='utf-8')
                            alternative=t/'texture-bank.bin'
                            p=subprocess.run([str(fxc),'/nologo','/T',profile,'/E','main','/Fo',str(alternative),str(hlsl)],capture_output=True,timeout=60)
                            if p.returncode==0 and alternative.is_file():
                                other=alternative.read_bytes()
                                try:
                                    reflect(other,stage)
                                except (ValueError,struct.error,UnicodeError):
                                    info['vertex_texture_retry']='reflection_rejected'
                                else:
                                    native=other
                                    alternative.replace(dst)
                                    info['host_contract']['vertex_constant_texture']={'sampler':3,'format':'A32B32G32R32F','width':256,'height':1,'mip':0,'filter':'point','logical_registers':256,'reads':count}
                            else:
                                info['vertex_texture_retry']='fxc_rejected'
                                (out/(stem+'.vertex-bank.log')).write_bytes((p.stdout+p.stderr)[:65536])
            try:
                info['native_reflection'] = reflect(native, stage)
            except (ValueError, struct.error, UnicodeError) as exc:
                info['reflection_rejected'] = str(exc)
                try:
                    info['declaration_only'] = reflect(native,stage,strict_ctab=False)
                except (ValueError,struct.error,UnicodeError):
                    pass
            dst.replace(out/(stem+'.'+profile+'.bin'))
            return dict(info,status='compiled_candidate',bytecode_sha256=sha(native),bytes=len(native))
    except (OSError, ValueError, subprocess.TimeoutExpired) as exc:
        return dict(info,status='rejected',reason=type(exc).__name__)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('pack','out'):
        p.add_argument('--'+name,type=Path,required=True)
    p.add_argument('--cross',type=Path);p.add_argument('--fxc',type=Path)
    p.add_argument('--pairs',type=int,default=0,help='0 means all original pairs')
    p.add_argument('--workers',type=int,default=4)
    p.add_argument('--inventory-only',action='store_true')
    p.add_argument('--alpha-variants',action='store_true',help='compile both explicit native host alpha states for each PS')
    p.add_argument('--legacy-inputs',action='store_true',help='explicit experimental D3D9 input and host-flag ABI')
    p.add_argument('--retry-report',type=Path,help='owner-only previous full-bank report; recompile pairs with a failed shader or CTAB')

    a=p.parse_args(); out=a.out.resolve(); repo=Path(__file__).resolve().parents[3]
    require(out!=repo and repo not in out.parents and not out.exists() and 0<=a.pairs<=2597 and
            1<=a.workers<=8,'private new output and valid selection required')
    modules,pairs=load(a.pack)
    selected=pairs[:a.pairs or None]
    if a.retry_report:
        require(not a.pairs and a.alpha_variants and a.legacy_inputs,'retry requires full bank and same variant selection')
        previous=json.loads(a.retry_report.read_text(encoding='utf-8-sig'))
        require(previous['source_modules']==len(modules) and previous['source_pairs']==len(pairs) and previous['selected_pairs']==len(pairs) and previous['alpha_variants'] is True and previous['legacy_inputs'] is True,'prior report coverage')
        expected={(key,variant) for key,(stage,_) in modules.items() for variant in (('alpha0','alpha1') if stage==2 else (None,))}
        seen=set();retry=set()
        for row in previous['results']:
            key,variant=row['source'],row['variant'];ident=(key,variant)
            require(ident in expected and ident not in seen and row['spirv_sha256']==sha(modules[key][1]) and row['profile']==PROFILES[modules[key][0]][0],'prior report source identity')
            seen.add(ident)
            if row['status']!='compiled_candidate' or 'reflection_rejected' in row:retry.add(key)
        require(seen==expected and retry,'prior full report incomplete or no failed candidates')
        selected=[row for row in pairs if row[2] in retry or row[3] in retry]
        require(selected,'empty retry selection')
    keys=sorted({key for _,_,vs,ps in selected for key in (vs,ps)})
    if not a.inventory_only:
        require(a.cross and a.fxc and a.cross.is_file() and a.fxc.is_file(),'compiler executables required')
    out.mkdir(parents=True,exist_ok=False)
    jobs=[(key,variant) for key in keys for variant in (('alpha0','alpha1') if a.alpha_variants and modules[key][0]==2 else (None,))]
    rows=[]; tools={}
    if not a.inventory_only:
        cross,fxc=a.cross.resolve(),a.fxc.resolve()
        tools={'cross_sha256':sha(cross.read_bytes()),'fxc_sha256':sha(fxc.read_bytes())}
        with ThreadPoolExecutor(max_workers=a.workers) as pool:
            rows=list(pool.map(lambda job:compile_one(job[0],modules[job[0]],cross,fxc,out,job[1],a.legacy_inputs),jobs))
    good={(r['source'],r['variant']) for r in rows if r['status']=='compiled_candidate'}
    variants=('alpha0','alpha1') if a.alpha_variants else (None,)
    complete=sum((v,None) in good and all((s,k) in good for k in variants) for _,_,v,s in selected)
    from sm3_native_reflection import pair_linkage
    reflections={(r['source'],r['variant']):r['native_reflection'] for r in rows
                 if r['status']=='compiled_candidate' and 'native_reflection' in r}
    linked=0
    dcl_only_linked=0
    declaration_reports=dict(reflections)
    declaration_reports.update({(r['source'],r['variant']):r['declaration_only'] for r in rows if 'declaration_only' in r})
    linkage_failures=[]
    for effect,ordinal,v,s in selected:
        if (v,None) not in good or not all((s,k) in good for k in variants):
            continue
        try:
            declaration_checks=[pair_linkage(declaration_reports[v,None],declaration_reports[s,k]) for k in variants]
            if all(c['declaration_linkage'] for c in declaration_checks):
                dcl_only_linked+=1
        except (ValueError,KeyError):
            pass
        try:
            checks=[pair_linkage(reflections[v,None],reflections[s,k]) for k in variants]
            if all(c['declaration_linkage'] for c in checks):
                linked+=1
            else:
                linkage_failures.append({'effect':effect,'ordinal':ordinal,'checks':checks})
        except (ValueError,KeyError) as exc:
            linkage_failures.append({'effect':effect,'ordinal':ordinal,'reason':str(exc)})
    reflection_rejections={}
    for r in rows:
        if 'reflection_rejected' in r:
            reason=r['reflection_rejected']
            reflection_rejections[reason]=reflection_rejections.get(reason,0)+1
    by_profile={}
    for r in rows:
        k=r['profile']+':'+r['status']
        by_profile[k]=by_profile.get(k,0)+1
    summary={'source_modules':len(modules),'source_pairs':len(pairs),'selected_pairs':len(selected),
             'attempted':len(rows),'compiled_candidates':len(good),
             'complete_compiled_pairs':complete,'reflected_candidates':len(reflections),
             'declaration_linked_pairs':linked,'dcl_only_linked_pairs':dcl_only_linked,'reflection_rejections':reflection_rejections,'linkage_failures':linkage_failures,'alpha_variants':a.alpha_variants,'status_by_profile':by_profile,
             'tools':tools,'legacy_inputs':a.legacy_inputs,'prior_retry_report_sha256':sha(a.retry_report.read_bytes()) if a.retry_report else None,'runtime_verified':False,'installation_approved':False,'results':rows}
    (out/'report.json').write_text(json.dumps(summary,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({k:v for k,v in summary.items() if k not in ('results','linkage_failures')}))
    return 0 if a.inventory_only or len(good)==len(jobs) else 1


if __name__=='__main__':raise SystemExit(main())
