#!/usr/bin/env python3
"""Restore seven standalone BC3 textures and their dependent particle records.

Use existing source-pinned Xbox BC decoders and native TXFL writer. Preserve
all original PC texture records and the previously admitted 346 particles.
No claim of complete shader fidelity or runtime installation approval.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'bridge'/'tools'))
import build_hulk_pc_bridge as world
import xbox_texture_to_dds as bc
import packed_bc_mips
import build_texture_cache as cache
from stage_pc_full_bc_textures import envelope
import audit_pc_world_witnesses as evidence
from pc_dataset_codec import decode, need
from particle_codec import record as particle
from particle_material_witnesses import derive, convert
from stage_pc_particle_archive import PINS as PARTICLE_PINS

PINS={**PARTICLE_PINS,
      'pc_textures':'a0b1e95022564e91bc4548386cdb8f56ca5d3dacde1be683007018c42687007c',
      'xb_textures':'fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e'}
BASE={'PCLEFFEC.ARC':'06b5b074b5cf39fc61c650a90a294cf0fc62c38fe276d749ee33f7349b683e6a',
      'index.ind':'9ad3d38c8e55ef4a1db05be4a25412d991eda6a74afd24a35dba902ccc50bd9b'}
TEXTURES={0xf0fdddf1:(32,32,4),0x51213f1f:(64,64,5),0xcfac4801:(256,256,7),
          0xe5c8992c:(256,256,7),0xe99d587a:(32,32,4),0xfb28f794:(32,32,1),
          0x3a837043:(1024,1024,9)}
EFFECTS={0x0b192cd1,0x6fcef257,0x9b13b20c,0xbc95833e}


def sha(data):return hashlib.sha256(data).hexdigest()


def append(arc,rows,additions):
    end,names=world.parse_arc_footer(arc,rows);result=bytearray(arc[:end]);new=dict(rows)
    for k,(name,data) in sorted(additions.items()):
        need(k not in new and evidence.crc(name)==k,'new native resource identity')
        new[k]=(len(result),len(data),0);names[k]=(name,bytes(8));result.extend(data)
    directory=len(result);result.extend(world.pack_arc_footer(new,names,directory));struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,new)
    need(result[4:end]==arc[4:end] and all(new[k]==v for k,v in rows.items()),'original ARC bytes/offsets changed')
    for k,(_,data) in additions.items():need(evidence.record(result,new,k)==data,'native payload roundtrip')
    return bytes(result),new


def texture_payload(raw,key,streams):
    z=raw.index(0,4);name=raw[4:z];need(bc.resource_hash(name+b'_STREAM') not in streams,'external stream required')
    fmt,w,h=bc.descriptor(raw);need(fmt==0x14,'expected BC3')
    packed=struct.unpack_from('>I',raw,len(raw)-8)[0]!=0
    n,dds=(packed_bc_mips.decode if packed else bc.decode)(raw,key)
    need(n==name and cache.dds_info(dds)==(*TEXTURES[key],0x35545844),'texture source layout')
    native=envelope(name,raw[z+1],dds)
    need(cache.pc_dds(native,key)==(name,dds),'native texture payload')
    return name,native,packed


def prepare(paths,base,out,*,emitter_materials=False):
    paths={k:Path(paths[k]).resolve() for k in PINS};base,out=map(lambda p:Path(p).resolve(),(base,out));root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,base,*paths.values())),'private new output required')
    raw={k:p.read_bytes() for k,p in paths.items()};need(all(sha(raw[k])==v for k,v in PINS.items()),'original resource identity')
    old={n:(base/'Data'/n).read_bytes() for n in BASE};need(all(sha(old[n])==v for n,v in BASE.items()),'particle base generation')
    pg=world.parse_index(raw['pc_index']);p=dict(pg);x=evidence.groups(raw['xb_index'],'>');g=dict(world.parse_index(old['index.ind']))
    need(list(g)==list(p) and all(g[n]==p[n] for n in p if n!='PclEffects'),'unrelated particle base index mutation')
    need(len(g['PclEffects'])==346 and all(g['PclEffects'].get(k)==v for k,v in p['PclEffects'].items()),'particle base inventory')
    for arc,group,rows in ((raw['pc_textures'],'Textures',p),(raw['xb_textures'],'Textures',x),(raw['pc_datasets'],'Datasets',p),(raw['xb_particles'],'PclEffects',x)):
        evidence.checked_arc(arc,rows[group])
    world.parse_arc_footer(old['PCLEFFEC.ARC'],g['PclEffects'])
    need(not set(TEXTURES)&p['Textures'].keys() and set(TEXTURES)<=x['Textures'].keys(),'new texture inventory')
    textures={};texture_rows=[]
    for k in sorted(TEXTURES):
        source=evidence.record(raw['xb_textures'],x['Textures'],k);name,payload,packed=texture_payload(source,k,x['TexStreams'])
        textures[k]=(name,payload);texture_rows.append({'id':k,'name':name.decode('ascii'),'packed':packed,'source_sha256':sha(source),'native_sha256':sha(payload),'dimensions_mips':TEXTURES[k]})
    ta,tr=append(raw['pc_textures'],p['Textures'],textures)
    pc={}
    for k in p['Datasets']:
        _,groups=decode(evidence.record(raw['pc_datasets'],p['Datasets'],k),'<',p,k)
        for _,group,records in groups:
            if group=='PclEffects':
                for rid,data in records:need(pc.setdefault(rid,data)==data,'conflicting original particle copies')
    need(pc.keys()==p['PclEffects'].keys() and all(evidence.record(old['PCLEFFEC.ARC'],g['PclEffects'],k)==b for k,b in pc.items()),'original particle payloads')
    xb={k:evidence.record(raw['xb_particles'],x['PclEffects'],k) for k in x['PclEffects']};mapping,witnesses=derive(pc,xb)
    flags={m[0] for k,b in pc.items() for m in particle(b,k,'<')[1].materials};additions={};rows=[];deferred=[]
    for k in sorted(xb.keys()-pc.keys()):
        try:payload,projections=convert(xb[k],k,mapping,flags,tr,p['Sounds'])
        except ValueError as exc:
            need(k not in g['PclEffects'],'previously admitted effect now rejected')
            deferred.append({'id':k,'reason':str(exc)});continue
        if k in g['PclEffects']:
            need(evidence.record(old['PCLEFFEC.ARC'],g['PclEffects'],k)==payload,'previous particle changed');continue
        name=payload[6:payload.index(0,6)];additions[k]=(name,payload)
        rows.append({'id':k,'name':name.decode('ascii'),'source_sha256':sha(xb[k]),'native_sha256':sha(payload),'material_projections':projections})
    need(set(additions)==EFFECTS and len(deferred)==20,'new particle dependency census: '+str(sorted(additions)))
    pa,pr=append(old['PCLEFFEC.ARC'],g['PclEffects'],additions)
    emitter_proofs=[];emitter_counts={};extra_rows=[]
    if emitter_materials:
        from particle_emitter_witnesses import derive as derive_emitter
        extra,emitter_proofs,emitter_counts=derive_emitter(pc,xb,mapping)
        expanded={**mapping,**extra};new={};remaining=[]
        for row in deferred:
            k=row['id']
            try:payload,projections=convert(xb[k],k,expanded,flags,tr,p['Sounds'])
            except ValueError as exc:
                remaining.append({'id':k,'reason':str(exc)});continue
            used=[v for v in projections if v['source'] in extra]
            need(used,'new particle has no additional emitter witness')
            for v in used:v['policy']='repeated_authored_emitter_projection'
            name=payload[6:payload.index(0,6)];new[k]=(name,payload)
            extra_rows.append({'id':k,'name':name.decode('ascii'),'source_sha256':sha(xb[k]),
                               'native_sha256':sha(payload),'material_projections':projections,
                               'additional_policy':'repeated_authored_emitter_projection'})
        need(len(new)==7 and len(remaining)==13,'additional emitter candidate census')
        pa,pr=append(pa,pr,new);deferred=remaining
    index=world.pack_index([(n,tr if n=='Textures' else pr if n=='PclEffects' else r) for n,r in pg])
    need(dict(world.parse_index(index))=={**p,'Textures':tr,'PclEffects':pr} and len(pr)==(357 if emitter_materials else 350) and len(tr)==1372,'combined native index')
    files={'TEXTURES.ARC':ta,'PCLEFFEC.ARC':pa,'index.ind':index}
    report={'format':'HulkPC-particle-texture-dependencies-v1','source_pins':PINS,'files':{n:sha(b) for n,b in files.items()},'textures':texture_rows,'added_effects':rows,'deferred_effects':deferred,'total_particles':len(pr),'total_textures':1372,'original_offsets_preserved':True,'full_xbox_material_fidelity_verified':False,'runtime_verified':False,'installation_approved':False}
    if emitter_materials:
        report.update(format='HulkPC-particle-emitter-projection-v1',emitter_witnesses=emitter_proofs,
                      emitter_census=emitter_counts,additional_emitter_effects=extra_rows)
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        for n,b in files.items():(data/n).write_bytes(b)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return {k:v for k,v in report.items() if k not in ('source_pins','textures','added_effects','deferred_effects')}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in PINS:p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    for k in ('base','out'):p.add_argument('--'+k,type=Path,required=True)
    p.add_argument('--emitter-materials',action='store_true',help='opt in to repeated original emitter material projections')
    a=p.parse_args();print(json.dumps(prepare(vars(a),a.base,a.out,emitter_materials=a.emitter_materials),indent=2))
