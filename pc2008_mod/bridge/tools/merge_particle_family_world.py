#!/usr/bin/env python3
"""Combine exact existing model/QuickData and expanded particle/texture generations.

Keep the original PC DATASETS unchanged, including legacy mission QuickData
variants. Verify original payloads and the entire native particle dependency
set before writing one index. This is a partial, offline candidate only.
"""
import argparse
from collections import Counter
import hashlib
import json
import mmap
from pathlib import Path
import sys
import tempfile

import build_hulk_pc_bridge as world
from merge_breakable_particles import pinned, read_candidate, need, payload
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from stage_pc_particle_family import BASE as PARTICLE_BASE, SMALL
from particle_codec import record as parse_particle
from pc_dataset_codec import decode

PREVIOUS={'index.ind':'93de3909b8e4c983dce60efdf4426826bdbfd6fe1f3a132c394581d091efccdc',
          'MODELS.ARC':'019277d3790d5d56b3cb253c90d7cf0d8c194db89e7a299293ff8bdc525dc8dd',
          'QUICKDAT.ARC':'64f7924a172b500b3c20843cd028dcbb632ed3cd546c25f8f70148416d93f490',
          'PCLEFFEC.ARC':'06b5b074b5cf39fc61c650a90a294cf0fc62c38fe276d749ee33f7349b683e6a'}
EXPANDED={'index.ind':'ca36c02aa6d2b30e775236865dc89ae7603c97bb4d0fb734d49080cb0a42d6e8',
          'PCLEFFEC.ARC':'73b5a6169732c5f1d967a8471faa5158855f340407dfc89c55b5dd460338baef',
          'TEXTURES.ARC':PARTICLE_BASE['TEXTURES.ARC']}
ORIGINAL={'Models':'7823900ab4c24a0155726bd28137f6137f227edc212bac8bdbc75d2887a7a94d',
          'QuickDatas':'03a6f92ae18dbe27e84f5eccac4304489c42754fd5f44271e1306372a73c65aa',
          'Textures':'a0b1e95022564e91bc4548386cdb8f56ca5d3dacde1be683007018c42687007c'}
DATASETS='c7bd0931931d9a7fa947607e59727624b00f6aadef5e09c45fe395a171771fd3'
GROUPS={'Models':'MODELS.ARC','QuickDatas':'QUICKDAT.ARC','PclEffects':'PCLEFFEC.ARC','Textures':'TEXTURES.ARC'}
EXPECTED={'Models':2096,'QuickDatas':2345,'PclEffects':358,'Textures':1372}


def sha(raw):return hashlib.sha256(raw).hexdigest()


def preserve(earlier,old_rows,later,new_rows,*,check_metadata=True):
    end,names=world.parse_arc_footer(earlier,old_rows)
    new_end,new_names=world.parse_arc_footer(later,new_rows)
    need(new_end>=end and all(new_rows.get(k)==v for k,v in old_rows.items()) and
         all(v[0]>=end for k,v in new_rows.items() if k not in old_rows) and
         later[4:end]==earlier[4:end],'append-only resource generation changed')
    if check_metadata:need(all(new_names[k]==v for k,v in names.items()),'original resource metadata changed')


def merge(base,previous,expanded,original):
    p=dict(world.parse_index(base));a=dict(world.parse_index(previous['index.ind']));b=dict(world.parse_index(expanded['index.ind']))
    need(list(p)==list(a)==list(b),'index group order')
    need(all(a[g]==p[g] for g in p if g not in ('Models','QuickDatas','PclEffects')) and
         all(b[g]==p[g] for g in p if g not in ('PclEffects','Textures')),'unrelated resource index mutation')
    need(len(a['PclEffects'])==346 and len(b['PclEffects'])==358 and SMALL in b['PclEffects'],'particle generation inventory')
    preserve(previous['PCLEFFEC.ARC'],a['PclEffects'],expanded['PCLEFFEC.ARC'],b['PclEffects'])
    final={**a,'PclEffects':b['PclEffects'],'Textures':b['Textures']}
    files={'MODELS.ARC':previous['MODELS.ARC'],'QUICKDAT.ARC':previous['QUICKDAT.ARC'],
           'PCLEFFEC.ARC':expanded['PCLEFFEC.ARC'],'TEXTURES.ARC':expanded['TEXTURES.ARC']}
    for group,filename in GROUPS.items():
        rows=final[group];need(len(rows)==EXPECTED[group] and all(rows.get(k)==v for k,v in p[group].items()),'merged resource inventory: '+group)
        world.parse_arc_footer(files[filename],rows)
        if group in ORIGINAL:preserve(original[group],p[group],files[filename],rows)
    index=world.pack_index(list(final.items()));need(world.parse_index(index)==list(final.items()),'merged index roundtrip')
    files['index.ind']=index;return files,final


def validate_embedded(datasets,p,final,files,original):
    need(sha(datasets)==DATASETS,'original DATASETS identity');world.parse_arc_footer(datasets,p['Datasets'])
    counts=Counter();variants=[];unique={g:set() for g in GROUPS}
    for key in p['Datasets']:
        name,groups=decode(payload(datasets,p['Datasets'],key),'<',p,key)
        for _,group,records in groups:
            if group not in GROUPS:continue
            for rid,data in records:
                current=payload(files[GROUPS[group]],final[group],rid);counts[group]+=1;unique[group].add(rid)
                if group in ORIGINAL:
                    before=payload(original[group],p[group],rid)
                    need(current==before,'candidate replaced an original embedded resource')
                    if data!=before:
                        need(group=='QuickDatas','unexpected embedded resource variant')
                        variants.append({'dataset':key,'resource':rid,'dataset_name':name.decode('ascii'),
                                         'embedded_sha256':sha(data),'standalone_sha256':sha(before)})
                else:need(current==data,'original embedded particle payload changed')
    need(dict(counts)=={'Models':3667,'QuickDatas':5317,'PclEffects':1488,'Textures':3107} and
         {g:len(v) for g,v in unique.items()}=={'Models':1819,'QuickDatas':2338,'PclEffects':310,'Textures':1365},'embedded resource census')
    need(len(variants)==12 and {v['resource'] for v in variants}=={0x1fbc5a9d,0x86b50b27,0xf6dfffa8,0x81d8cf3e},'original mission QuickData variant census')
    return {'records':dict(counts),'unique':{g:len(v) for g,v in unique.items()},'original_mission_variants':variants,'datasets_unchanged':True}


def validate_particles(arc,groups):
    counts=Counter()
    for key in groups['PclEffects']:
        _,parsed=parse_particle(payload(arc,groups['PclEffects'],key),key,'<')
        need(all(t in groups['Textures'] for _,t,_,_ in parsed.materials),'unresolved particle texture')
        need(all(s in groups['Sounds'] for s in parsed.sounds),'unresolved particle sound')
        counts.update(effects=1,emitters=sum(parsed.types.values()),texture_references=len(parsed.materials),sound_references=len(parsed.sounds))
    need(counts=={'effects':358,'emitters':1513,'texture_references':914,'sound_references':13},'particle dependency census')
    return dict(counts)


def prepare(pc_index,pc_models,pc_quick,pc_textures,pc_datasets,previous,expanded,out):
    pc_index,pc_models,pc_quick,pc_textures,pc_datasets,previous,expanded,out=map(lambda p:Path(p).resolve(),(pc_index,pc_models,pc_quick,pc_textures,pc_datasets,previous,expanded,out))
    root=Path(__file__).resolve().parents[3]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,pc_index,pc_models,pc_quick,pc_textures,pc_datasets,previous,expanded)),'private new output required')
    base=pinned(pc_index,world.SHA256_PC_INDEX,world.INDEX_LIMIT);p=dict(world.parse_index(base))
    original={g:pinned(path,ORIGINAL[g],world.ARC_LIMIT) for g,path in (('Models',pc_models),('QuickDatas',pc_quick),('Textures',pc_textures))}
    files,groups=merge(base,read_candidate(previous,PREVIOUS),read_candidate(expanded,EXPANDED),original)
    need(pc_datasets.is_file() and not pc_datasets.is_symlink(),'original DATASETS path')
    with pc_datasets.open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as ds:
        embedded=validate_embedded(ds,p,groups,files,original)
    particle=validate_particles(files['PCLEFFEC.ARC'],groups)
    report={'format':'HulkPC-model-particle-quickdata-texture-candidate-v1','files':{n:sha(b) for n,b in files.items()},'inventory':EXPECTED,'embedded':embedded,'particle_dependencies':particle,'complete_resource_graph_verified':False,'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        for n,b in files.items():(data/n).write_bytes(b)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('pc-index','pc-models','pc-quick','pc-textures','pc-datasets','previous','expanded','out'):p.add_argument('--'+n,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.pc_index,a.pc_models,a.pc_quick,a.pc_textures,a.pc_datasets,a.previous,a.expanded,a.out),indent=2))
