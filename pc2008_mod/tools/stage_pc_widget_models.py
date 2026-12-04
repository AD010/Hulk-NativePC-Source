#!/usr/bin/env python3
"""Append three original USA widget models using complete native PC witnesses.

Only the explicitly witnessed quad family is admitted. No general material
projection, shader substitution, or live game installation is authorized.
"""
import argparse
import json
from pathlib import Path
import struct
import tempfile

import numpy as np
from stage_pc_empty_models import world, evidence, PINS, need, sha, KEYS
from audit_model_material_layout import surfaces
from model_mesh_groups import read
from model_footer_codec import convert as footer
from stage_sm3_geometry import xenos_half_to_float

BASE={'MODELS.ARC':'019277d3790d5d56b3cb253c90d7cf0d8c194db89e7a299293ff8bdc525dc8dd',
      'index.ind':'f5a069d3ac2da624027bdb6ffa3c3829c046799c52f2320a42800f9c629e04a3'}
WITNESSES=(0xf0b2dc9c,0xe5cc28d2,0x4c24e904,0x3a8cb173)
TARGETS={0xd8a11f45:'uiwidget_leaderboard_stripe',0x898670ad:'uiwidget_pauseblackbar',
         0xd60db3e7:'uiwidget_leaderboard_background'}
XDECL='0200000c2e050014100a001800050100'
PDECL=bytes.fromhex('0200000c0305001c040a00')


def quad(raw,key,index,order):
    name,start,mats=surfaces(raw,key,order,index['Textures'])
    end,groups=read(raw,start,order,len(mats))
    need(len(mats)==len(groups)==1 and len(groups[0]['meshes'])==1,'widget quad ownership')
    m=mats[0];g=groups[0];mesh=g['meshes'][0]
    need(mesh['material_index']==0 and mesh['vertices']==4 and mesh['indices']==6 and
         g['group_id']==-1 and not g['aux_words'] and len(raw)-end==116,'widget quad layout')
    need(mesh['declaration']==(XDECL if order=='>' else PDECL.hex()) and
         mesh['source_stride']==(28 if order=='>' else 32),'widget vertex declaration')
    return name,m,g,mesh,end


def serialize(raw,key,xb,pc,material):
    name,m,g,mesh,end=quad(raw,key,xb,'>')
    z=raw.index(0,6);kind=raw[z+1:z+2]
    need(raw[z+2:m['name_offset']]==struct.pack('>I',1),'widget material count')
    out=bytearray(b'\x01\0\0\0\0\0'+name.encode('ascii')+b'\0'+kind+struct.pack('<I',1))
    out.extend(m['name'].encode('ascii')+b'\0'+material)
    out.extend(struct.pack('<fIi6fIBI',1.,1,g['group_id'],*g['bounds'],0,0,1))
    out.extend(struct.pack('<I3B',0,3,32,0)+PDECL+struct.pack('<II',6,4))
    out.extend(struct.pack('<6H',*struct.unpack_from('>6H',raw,mesh['index_offset'])))
    for i in range(4):
        at=mesh['vertex_offset']+28*i
        # Float position bits are preserved, UV lanes use the verified Xenos
        # extended half conversion; the redundant source ordinal is removed.
        need(struct.unpack_from('>f',raw,at+24)[0]==float(i),'widget vertex ordinal')
        out.extend(struct.pack('<3I',*struct.unpack_from('>3I',raw,at)))
        out.extend(xenos_half_to_float(np.array(struct.unpack_from('>4H',raw,at+12),dtype=np.uint16)).tobytes())
        out.extend(raw[at+20:at+24][::-1])
    palette=mesh['bone_palette'];out.extend(struct.pack('<H'+'H'*len(palette)+'I',len(palette),*palette,0))
    out.extend(footer(raw[end:],'>','<'))
    result=bytes(out);pn,pm,pg,pmesh,pe=quad(result,key,pc,'<')
    need(pn==name and pm['name']==m['name'] and pg['bounds']==g['bounds'] and
         pmesh['bone_palette']==palette and footer(result[pe:],'<','>')==raw[end:], 'native widget roundtrip')
    return result


def prove(pc,xb,pa,xa):
    mapping={};proof=[];additions={};rows=[]
    for key in WITNESSES:
        p=evidence.record(pa,pc['Models'],key);x=evidence.record(xa,xb['Models'],key)
        pn,pm,_,_,_=quad(p,key,pc,'<');xn,xm,_,_,_=quad(x,key,xb,'>')
        need(pn==xn and pm['name']==xm['name'],'widget witness identity')
        source=x[xm['header_offset']:xm['end']];native=p[pm['header_offset']:pm['end']]
        need(mapping.setdefault(source,native)==native,'conflicting native material witness')
        result=serialize(x,key,xb,pc,native)
        # Ticker's source footer differs only in its authored Z bounds.
        # Do not copy those bounds to another model or alter source values.
        if key==0xf0b2dc9c:
            _,_,pg,_,pe=quad(p,key,pc,'<');_,_,xg,_,xe=quad(x,key,xb,'>')
            need(result[:pe]==p[:pe] and result[pe+48:]==p[pe+48:] and
                 p[pe:pe+48]==struct.pack('<6f',*pg['bounds'])*2 and
                 x[xe:xe+48]==struct.pack('>6f',-64.,-2.,0.492809534072876,64.,2.,0.492809534072876)*2,
                 'ticker authored footer bounds witness')
        else:need(result==p,'complete original PC model witness mismatch: '+pn)
        proof.append({'id':key,'name':pn,'pc_sha256':sha(p),'xb_sha256':sha(x),'complete_byte_match':result==p})
    need(len(mapping)==2,'widget material body census')
    for key,name in TARGETS.items():
        need(key not in pc['Models'],'unexpected original PC widget')
        x=evidence.record(xa,xb['Models'],key);xn,m,_,_,_=quad(x,key,xb,'>')
        source=x[m['header_offset']:m['end']];need(xn==name and source in mapping,'unwitnessed widget material')
        _,_,group,_,end=quad(x,key,xb,'>')
        need(x[end:end+48]==struct.pack('>6f',*group['bounds'])*2,'target footer/group bounds differ')
        native=serialize(x,key,xb,pc,mapping[source]);additions[key]=(name.encode('ascii'),native)
        rows.append({'id':key,'name':name,'source_sha256':sha(x),'native_sha256':sha(native)})
    return additions,proof,rows


def prepare(paths,base,out):
    paths={k:Path(paths[k]).resolve() for k in KEYS};base,out=map(lambda p:Path(p).resolve(),(base,out));root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,base,*paths.values())),'private new output required')
    raw={k:p.read_bytes() for k,p in paths.items()};need(all(sha(raw[k])==PINS[k] for k in KEYS),'original model identity')
    pc=evidence.groups(raw['pc_index'],'<');xb=evidence.groups(raw['xb_index'],'>');pa=raw['pc_models'];xa=raw['xb_models']
    evidence.checked_arc(pa,pc['Models']);evidence.checked_arc(xa,xb['Models'])
    files={n:(base/'Data'/n).read_bytes() for n in BASE};need({n:sha(b) for n,b in files.items()}==BASE,'pinned 2096-model base')
    groups=world.parse_index(files['index.ind']);g=dict(groups);old=g['Models'];arc=files['MODELS.ARC'];end,names=world.parse_arc_footer(arc,old)
    need(list(g)==list(pc) and all(g[n]==pc[n] for n in pc if n!='Models') and len(old)==2096 and all(old.get(k)==v for k,v in pc['Models'].items()),'original model index')
    oe,on=world.parse_arc_footer(pa,pc['Models']);need(arc[4:oe]==pa[4:oe] and all(names[k]==v for k,v in on.items()),'original model bytes')
    additions,proof,records=prove(pc,xb,pa,xa);rows=dict(old);result=bytearray(arc[:end])
    for k,(name,payload) in sorted(additions.items()):
        need(k not in rows and evidence.crc(name)==k,'new widget identity')
        rows[k]=(len(result),len(payload),0);names[k]=(name,bytes(8));result.extend(payload)
    directory=len(result);result.extend(world.pack_arc_footer(rows,names,directory));struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,rows);need(result[4:end]==arc[4:end] and all(rows[k]==v for k,v in old.items()),'previous model bytes/offsets')
    index=world.pack_index([(n,rows if n=='Models' else r) for n,r in groups]);need(dict(world.parse_index(index))=={**g,'Models':rows} and len(rows)==2099,'widget index roundtrip')
    files={'MODELS.ARC':bytes(result),'index.ind':index}
    report={'format':'HulkPC-native-widget-model-candidate-v1','files':{n:sha(b) for n,b in files.items()},'total_models':2099,'visible_models_added':3,'whole_pc_model_witnesses':proof,'records':records,'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        for n,b in files.items():(data/n).write_bytes(b)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in KEYS:p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    for k in ('base','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(vars(a),a.base,a.out),indent=2))
