#!/usr/bin/env python3
"""Append one newly dependency-complete original particle to the pinned 358 bank.

Merge the authenticated 7305-record full-resolution texture index with an
existing world generation without reverting unrelated groups. The source
material has no Xbox extra layers; no guessed shader/material substitution.
This produces only PCLEFFEC.ARC and index.ind; the separately pinned texture
archive and the existing world's other archives must accompany that index.
Offline candidate, not installation or live visual acceptance.
"""
import argparse
import hashlib
import json
import mmap
from pathlib import Path
import sys
import tempfile

import build_hulk_pc_bridge as world
from stage_pc_cube_textures import footer
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from particle_codec import record
from stage_pc_particle_textures import append
from stage_pc_particle_archive import PINS
from audit_pc_world_witnesses import groups, checked_arc, record as arc_record

PARTICLES='73b5a6169732c5f1d967a8471faa5158855f340407dfc89c55b5dd460338baef'
TEXTURE_INDEX='aa84712c9e47e7e7ab507db6eda90c2708795811bf1f536fc9538e2111d8a047'
TEXTURE_ARC='27e0b07b5c80d1f791691302db0c5f8316eaeba69fcd40ebf1f065ed264c9b03'
NATIVE='41acfc4b9209ac28ef03d6487c59f5781b97f3d8fd2a646045add6ae3f0f5cd4'
FINAL='190a357666a12326fce4f4a367f141c4b0655b7d7ecfecf7949524635640e341'
LEAF=0x5d242130

def sha(raw):
    return hashlib.sha256(raw).hexdigest()

def need(ok,msg):
    if not ok:raise ValueError(msg)

def merge(base_index,particle_arc,texture_index,texture_arc,xb_index,xb_particles,out):
    base_index,particle_arc,texture_index,texture_arc,xb_index,xb_particles,out=map(
        lambda p:Path(p).resolve(),(base_index,particle_arc,texture_index,texture_arc,xb_index,xb_particles,out))
    root=Path(__file__).resolve().parents[3]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents
        for p in (root,base_index,particle_arc,texture_index,texture_arc,xb_index,xb_particles)),
        'private new output required')
    old=world.parse_index(base_index.read_bytes());g=dict(old)
    pa,ti,xi,xa=(p.read_bytes() for p in (particle_arc,texture_index,xb_index,xb_particles))
    need(tuple(map(sha,(pa,ti,xi,xa)))==(PARTICLES,TEXTURE_INDEX,PINS['xb_index'],PINS['xb_particles']),
         'original/previous generation identity')
    tr=dict(world.parse_index(ti))['Textures'];pr=g['PclEffects']
    need(len(pr)==358 and LEAF not in pr and len(tr)==7305,'native generation inventory')
    world.parse_arc_footer(pa,pr)
    # Original and all earlier appended texture IDs must survive; offsets of
    # imported textures may change, so the old TEXTURES.ARC must be replaced as
    # an entire archive, never combined with its stale index table.
    need(g['Textures'].keys()<=tr.keys(),'full texture generation loses existing IDs')
    with texture_arc.open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as t:
        need(sha(t)==TEXTURE_ARC,'full texture archive identity')
        footer(t,tr)
    x=groups(xi,'>')['PclEffects'];checked_arc(xa,x)
    flags=set()
    for k in pr:
        _,p=record(arc_record(pa,pr,k),k,'<')
        flags.update(m[0] for m in p.materials)
    raw=arc_record(xa,x,LEAF);_,src=record(raw,LEAF,'>')
    need(not src.sounds and len(src.materials)==2 and
         all(e==(0,0,0) and w==0 and f&0xff800000 in flags and t in tr
             for f,t,e,w in src.materials),'leaf material dependency or unsupported extension')
    native,_=record(raw,LEAF,'>','<')
    _,dst=record(native,LEAF,'<')
    need(sha(native)==NATIVE and dst.classes==src.classes and dst.types==src.types and
         dst.sounds==src.sounds and dst.materials==[(f&0xff800000,t,(),w)
             for f,t,e,w in src.materials],'native leaf payload drift')
    name=native[6:native.index(0,6)];need(name==b'pcl_prop_leaves_yellow_01','leaf name')
    final,rows=append(pa,pr,{LEAF:(name,native)})
    need(len(rows)==359 and sha(final)==FINAL,'final particle bank identity')
    for k in rows:
        _,p=record(arc_record(final,rows,k),k,'<')
        need(all(t in tr for _,t,_,_ in p.materials) and
             all(s in g['Sounds'] for s in p.sounds),'native particle direct dependency missing')
    merged=[(n,rows if n=='PclEffects' else tr if n=='Textures' else r) for n,r in old]
    idx=world.pack_index(merged);need(world.parse_index(idx)==merged,'native index roundtrip')
    report={'format':'HulkPC-full-texture-particle-359-v1','total_particles':359,'additional_particles':49,
            'source_particle_sha256':sha(raw),'native_particle_sha256':NATIVE,
            'required_texture_arc_sha256':TEXTURE_ARC,'files':{'PCLEFFEC.ARC':FINAL,'index.ind':sha(idx)},
            'unrelated_index_groups_preserved':True,'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';stage.mkdir()
        (stage/'PCLEFFEC.ARC').write_bytes(final);(stage/'index.ind').write_bytes(idx)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n');stage.rename(out)
    return report

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('base-index','particle-arc','texture-index','texture-arc','xb-index','xb-particles','out'):
        p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(merge(a.base_index,a.particle_arc,a.texture_index,a.texture_arc,a.xb_index,a.xb_particles,a.out),indent=2))
