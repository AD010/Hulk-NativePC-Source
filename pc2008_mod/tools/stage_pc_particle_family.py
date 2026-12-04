#!/usr/bin/env python3
"""Append the small-concrete effect using its authored big-concrete sibling.

One exact source family is admitted, not a universal single-witness rule.
The PC projection does not reproduce additional Xbox material layers.
"""
import argparse
import json
from pathlib import Path
import tempfile

from stage_pc_particle_textures import append, sha, world, evidence, need
from particle_emitter_witnesses import emitters
from particle_material_witnesses import inspect, convert
from pc_dataset_codec import decode
from stage_pc_particle_archive import PINS

BASE={'index.ind':'618fdc4d6ed92aaa2318d8b1c926b0b227170f266ae19f0fa3bd039581a0a6e0',
      'PCLEFFEC.ARC':'e29a47087da00f922e510e5a1653282832549e5d77b2d7dd4759442d40cf7871',
      'TEXTURES.ARC':'92fdaeaf0bc1e694220dfc48148d7d77d2261926545c6f5439efb3cd53078bab'}
BIG=0x1d999d45
SMALL=0xf7926dba


def sibling_projection(pc,xb,small):
    p=emitters(pc,BIG,'<');x=emitters(xb,BIG,'>');s=emitters(small,SMALL,'>')
    common=p.keys()&x.keys()&s.keys()
    need(len(p)==len(x)==len(s)==5 and len(common)==4,'concrete emitter identity')
    mapping={};proof=[]
    for ident in sorted(common):
        pm,_=p[ident];xm,_=x[ident];sm,_=s[ident]
        need(xm==sm and pm[:2]==xm[:2] and pm[2:]==((),0),'concrete authored material mismatch')
        need(mapping.setdefault(xm,pm)==pm,'conflicting concrete material')
        proof.append({'emitter':ident[0],'time_bits':ident[1],'xbox_material':xm,'pc_material':pm})
    # The final emitter has a different identity in the small variant, but
    # both originals contain precisely the same simple material tuple.
    remaining=set(s)-common;need(len(remaining)==1,'concrete remaining emitter count')
    mat=s[next(iter(remaining))][0]
    need(mat[2:]==((0,0,0),0) and any(v[0]==mat for k,v in x.items() if k not in common) and
         any(v[0]==(mat[0],mat[1],(),0) for k,v in p.items() if k not in common),'concrete simple material witness')
    mapping[mat]=(mat[0],mat[1],(),0)
    return mapping,proof


def prepare(paths,base,out):
    paths={k:Path(paths[k]).resolve() for k in PINS};base,out=map(lambda p:Path(p).resolve(),(base,out));root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,base,*paths.values())),'private new output required')
    raw={k:p.read_bytes() for k,p in paths.items()};need(all(sha(raw[k])==v for k,v in PINS.items()),'original particle source identity')
    files={n:(base/'Data'/n).read_bytes() for n in BASE};need({n:sha(v) for n,v in files.items()}==BASE,'pinned 357-particle generation')
    p=evidence.groups(raw['pc_index'],'<');x=evidence.groups(raw['xb_index'],'>');groups=world.parse_index(files['index.ind']);g=dict(groups)
    need(list(p)==list(g) and all(g[n]==p[n] for n in p if n not in ('PclEffects','Textures')),'unrelated base index change')
    need(len(g['PclEffects'])==357 and SMALL not in g['PclEffects'] and BIG in p['PclEffects'] and len(g['Textures'])==1372,'concrete base inventory')
    for group,filename in (('PclEffects','PCLEFFEC.ARC'),('Textures','TEXTURES.ARC')):
        world.parse_arc_footer(files[filename],g[group]);need(all(g[group].get(k)==v for k,v in p[group].items()),'original resource offsets changed')
    evidence.checked_arc(raw['pc_datasets'],p['Datasets']);evidence.checked_arc(raw['xb_particles'],x['PclEffects'])
    original=evidence.record(files['PCLEFFEC.ARC'],g['PclEffects'],BIG)
    copies=[];flags=set()
    for k in p['Datasets']:
        _,embedded=decode(evidence.record(raw['pc_datasets'],p['Datasets'],k),'<',p,k)
        for _,group,rows in embedded:
            if group!='PclEffects':continue
            for rid,b in rows:
                need(evidence.record(files['PCLEFFEC.ARC'],g[group],rid)==b,'original embedded particle differs')
                if rid==BIG:copies.append(k)
    need(copies,'missing authentic PC sibling')
    for k in p['PclEffects']:
        _,m=inspect(evidence.record(files['PCLEFFEC.ARC'],g['PclEffects'],k),k,'<');flags.update(v[0] for v,_,_ in m)
    xb=evidence.record(raw['xb_particles'],x['PclEffects'],BIG);small=evidence.record(raw['xb_particles'],x['PclEffects'],SMALL)
    mapping,proof=sibling_projection(original,xb,small)
    native,projections=convert(small,SMALL,mapping,flags,g['Textures'],g['Sounds'])
    for row in projections:row['policy']='original_concrete_sibling_projection'
    name=native[6:native.index(0,6)];need(name==b'pcl_prop_concrete_sml_01','small concrete resource identity')
    files['PCLEFFEC.ARC'],rows=append(files['PCLEFFEC.ARC'],g['PclEffects'],{SMALL:(name,native)})
    final=[(n,rows if n=='PclEffects' else r) for n,r in groups];files['index.ind']=world.pack_index(final)
    need(world.parse_index(files['index.ind'])==final and len(rows)==358,'family index roundtrip')
    report={'format':'HulkPC-particle-concrete-sibling-v1','files':{n:sha(b) for n,b in files.items()},'total_particles':358,'additional_xbox_effects':48,'source_id':SMALL,'sibling_id':BIG,'original_pc_dataset_witnesses':copies,'material_witnesses':proof,'projections':projections,'full_xbox_material_fidelity_verified':False,'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        for n,b in files.items():(data/n).write_bytes(b)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in PINS:p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    for k in ('base','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(vars(a),a.base,a.out),indent=2))
