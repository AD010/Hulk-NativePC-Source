#!/usr/bin/env python3
"""Consolidate two authenticated private FXC runs, preserving each complete pass.
All binary programs, source hashes, alpha variants and CTAB/DCL are revalidated.
This is a private compilation bank, not a PC material ABI or install approval.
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
from sm3_alpha_variants import specialize_alpha
from sm3_native_reflection import reflect, pair_linkage

RUNS=(
    (295,'ebb6de87480aed3257ccdc550a75e7baeab90232515b19dcacadf6f87a79cee8'),
    (296,'850acaf5cd144919dfa9dcffaf1a5c5682f8b984497074f6fe7388b0575e51ee'),
)
PREVIOUS_REPORT='c75363d3b79c5175cab6f454eff83720ddc727543bdb570eac1ff2e42a1cfdeb'


def require(ok,message):
    if not ok:raise ValueError(message)


def file_sha(path):
    with Path(path).open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()


def read_report(z):
    names=z.namelist()
    require(len(names)==len(set(names)) and len(names)<=30000,'duplicate or excessive archive entries')
    require(z.getinfo('report.json').file_size<=96<<20,'report extent')
    raw=z.read('report.json')
    return raw,json.loads(raw)


def identities(pairs):
    return {(key,variant) for _,_,v,p in pairs for key,variant in ((v,None),(p,'alpha0'),(p,'alpha1'))}


def index_report(report,modules,expected):
    require(report['source_modules']==len(modules) and report['source_pairs']==2597 and
            report['alpha_variants'] is True and report['legacy_inputs'] is True and
            report['runtime_verified'] is False and report['installation_approved'] is False,
            'unexpected compiler mode')
    require(report['attempted']==len(expected),'report coverage count')
    rows={}
    for r in report['results']:
        key,var=r['source'],r['variant'];ident=(key,var)
        require(ident in expected and ident not in rows,'unexpected or duplicate source variant')
        stage,source=modules[key]
        require(r['profile']==PROFILES[stage][0] and r['spirv_sha256']==sha(source),'source identity')
        if var is not None:
            require(r['variant_spirv_sha256']==sha(specialize_alpha(source,var=='alpha1')),'alpha variant identity')
        rows[ident]=r
    require(set(rows)==expected,'missing source variant')
    return rows


def accepted(r):
    return r['status']=='compiled_candidate' and 'native_reflection' in r and 'reflection_rejected' not in r


def candidate(z,r,stage):
    require(accepted(r),'unaccepted compiler result')
    name=r['source']+('.'+r['variant'] if r['variant'] is not None else '')+'.'+r['profile']+'.bin'
    size=z.getinfo(name).file_size
    require(12<=size<=524288 and size==r['bytes'],'native payload extent')
    data=z.read(name)
    require(sha(data)==r['bytecode_sha256'],'native payload digest')
    reflection=reflect(data,stage)
    require(reflection==r['native_reflection'],'native reflection drift')
    return name,data,reflection


def consolidate(pack,base,retry,out):
    modules,pairs=load(pack)
    paths=(Path(base),Path(retry))
    for path,(_,pin) in zip(paths,RUNS):
        require(file_sha(path)==pin,'unexpected private FXC run archive')
    out=Path(out).resolve();root=Path(__file__).resolve().parents[3]
    require(not out.exists() and out!=root and root not in out.parents,'private new output required')
    out.parent.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(base) as z0, zipfile.ZipFile(retry) as z1:
        raw,r0=read_report(z0);_,r1=read_report(z1)
        require(sha(raw)==PREVIOUS_REPORT and r1['prior_retry_report_sha256']==sha(raw),
                'retry generation not derived from exact baseline')
        old=index_report(r0,modules,identities(pairs))
        replacements=[p for p in pairs if any(not accepted(old[x]) for x in identities([p]))]
        require(len(replacements)==517 and r1['selected_pairs']==517,'retry pair coverage')
        new=index_report(r1,modules,identities(replacements))
        require(all(accepted(r) for r in new.values()),'incomplete retry result')
        manifest=[];passes=[];stats=Counter();symbols=Counter()
        with tempfile.TemporaryDirectory(prefix='.sm3-merge-',dir=out.parent) as tmp:
            stage_dir=Path(tmp)/'bank';stage_dir.mkdir()
            payloads=stage_dir/'programs';payloads.mkdir()
            for effect,ordinal,vs,ps in pairs:
                ids=((vs,None),(ps,'alpha0'),(ps,'alpha1'))
                replace=all(i in new for i in ids)
                require(replace or not any(i in new for i in ids),'partial pass replacement')
                rows=new if replace else old;archive=z1 if replace else z0
                run=296 if replace else 295
                refs=[];program_ids=[]
                for ident in ids:
                    r=rows[ident];stage=modules[ident[0]][0]
                    name,data,reflection=candidate(archive,r,stage)
                    require(not (payloads/name).exists(),'duplicate program output')
                    (payloads/name).write_bytes(data)
                    contract=r.get('host_contract')
                    require(isinstance(contract,dict),'missing host contract')
                    stats['programs']+=1
                    stats['vertex_texture_banks']+=bool(contract.get('vertex_constant_texture'))
                    stats['predecoded_vertex_inputs']+=bool(contract.get('predecoded_vertex_inputs'))
                    stats['numeric_vertex_inputs']+=bool(contract.get('numeric_vertex_inputs'))
                    stats['scalar_flags']+=bool(contract.get('host_scalar_flags'))
                    stats['texture_dimensions']+=bool(contract.get('texture_dimensions'))
                    stats['finite_bound']+=bool(contract.get('float_max_bits'))
                    stats['ambiguous_vertex_semantics']+=any(x['requires_original_declaration_witness'] for x in contract.get('native_vertex_semantics',[]))
                    for b in (reflection['ctab'] or {}).get('bindings',[]):
                        symbols[(r['profile'],b['name'])]+=1
                    manifest.append(dict(r,file='programs/'+name,compiler_run=run))
                    refs.append(reflection);program_ids.append(name)
                require(all(pair_linkage(refs[0],p)['declaration_linkage'] for p in refs[1:]),'pass linkage mismatch')
                passes.append(dict(effect=effect,ordinal=ordinal,vs=program_ids[0],alpha0=program_ids[1],alpha1=program_ids[2],compiler_run=run))
                stats['pairs']+=1;stats['pairs_from_'+str(run)]+=1
            require(stats['programs']==7791 and stats['pairs']==2597,'consolidated coverage')
            report={'format':'HulkPC-SM3-consolidated-private-v1','source_modules':5194,
                    'programs':manifest,'passes':passes,'counts':dict(stats),
                    'reflected_programs':7791,'declaration_linked_pairs':2597,
                    'compiler_archives':[{'run':r,'sha256':p} for r,p in RUNS],
                    'native_symbols':[{'profile':p,'name':n,'program_count':c} for (p,n),c in sorted(symbols.items())],
                    'material_abi_verified':False,'runtime_verified':False,'installation_approved':False}
            (stage_dir/'manifest.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
            require(not out.exists(),'output exists')
            stage_dir.rename(out)
    return {k:v for k,v in report.items() if k not in ('programs','passes')}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('pack','base','retry','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args()
    print(json.dumps(consolidate(a.pack,a.base,a.retry,a.out)))


if __name__=='__main__':main()
