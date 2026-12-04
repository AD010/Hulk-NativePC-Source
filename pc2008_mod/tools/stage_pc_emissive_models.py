#!/usr/bin/env python3
"""Append authenticated one-texture emissive and collision models.

The source material key is CRC32(class+parameters), not a resource name.
Only the explicitly witnessed unit-emissive material family and collision
family are admitted; source color/normal lanes absent from the Xbox mesh
are not guessed. The existing PC emissive declaration has a white COLOR0
witness. A candidate is not proof of live lighting or gamma equivalence.
"""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import struct
import tempfile
import zlib

import numpy as np
from stage_pc_empty_models import world, evidence, PINS, need, sha
from audit_model_material_layout import surfaces
from model_mesh_groups import read
from model_octvol_codec import convert as footer
import breakable_codec as breakable
from stage_pc_breakable_archive import xbox_names, pack as pack_breakables

SOURCE_EMISSIVE=0x67c34f4a
SOURCE_COLLISION=0x5dba1685
PC_EMISSIVE=0x61d217b2
PC_COLLISION=0xeeda7df3
BASE={'index.ind':'2e04662e525b6e4f3ea12d5d9445e3d6a8469495ec18caa37bad6480958246e4',
      'MODELS.ARC':'07dccc82448ce923a18723cdbd55441d2ca1a828a724786c7a3ff0b8ade779c2',
      'QUICKDAT.ARC':'bd173138aeb4e74dde6154c3a099db6a1a0bf7b62dda0f77804ded007abe9eb9'}
FINAL={'MODELS.ARC':'4dd4ce01888e9d33f10de65a89333d2c472aa35760f109ff5f83c04fc563a9f1',
       'QUICKDAT.ARC':'e494165f8b3ef1d537fab522d96df25209dbcb378969ce2c49d4127cc59ffefb',
       'index.ind':'c11276fbd2adb393b5e4528fe754e454ac6aa274bd204a0cbe9f751a7a59c6e2'}
TARGETS={
 0x03551779:'86dd35b130e920df0130895f602df61dbe5a39e378f38ae11294cc52803718ad',
 0x07c3b70d:'56ee91cf90b65f2dbc2dab957438fca3534392d8f2ce1ad03a74e0dd79e6c479',
 0x225e8c44:'aa6237d8a4bae6d7994341360795ef0d01c8868eb1728b5d7f99af43608052b7',
 0x4dbb0691:'91f88abb943a7396914b088d400f51ef67274807440780b3fa96bc8b6ad90bc8',
 0x5b39aeb8:'cfa22100369394d5ca9d00442bca5f4bdf6a2f34ba40a1039f2e12b88e5b19b6',
 0x6b6e2a49:'f8d9c386dc7280bb282ff5e1a2afe8b3e46db8c7b230f930b07242839351acdf',
 0x73af330b:'4fad10513dbe8f0c2624ccd3eccf091faa5e510498b1760b4a4ded3a89d4f1ea',
 0xb69c2f02:'cacc15e7686076c2c08bc2bf4f2e16c7f5cef26e7f4b991a45a50b446d4cebfe',
 0xc2dbc8b9:'ddca7cbdc74b9caf6d4b16f39317a9aaeea02d5f1973a613841129e190cb381e',
 0xc9693747:'9d546d84f485d0a44bd358a140398d0f3c3ddb70bb343172ec6fd07d3cb71396',
 0xcd9ce77a:'8e1ec98afec48afa29a696e1afabaf69ec630699f5b574bb6bc227c630e0469c',
 0xda392368:'241d1610c842728805fd1b8d301fbdfd07ce198f617ed758021ee27028d32e01'}
BREAKABLES={
 0x27e3effe:'196e8927369a22426f4e4d3168924dd068fec9805403aa0d20c263b4d83a14a1',
 0xa1779d50:'67525eace6add7bd1e44ae0c749df3a668f3088ef3be8f71fef6e2dfb9990bbb',
 0xecbf3c5b:'f98274dec75109005cf074df72b0d2e7cd52f376b4be9a1b01efeee48e2376dc',
 0xf8c39094:'6a62bafc5bb16e284df944a188164891c8da28e4244dd3957fe39155918d699d'}
XDECL='0200000c2e05001400050100'
PDECL=bytes.fromhex('0200000c0305001c040a00')

def material(raw,m,order):
    a=m['header_offset'];w=struct.unpack_from(order+'11I',raw,a)
    need(zlib.crc32(raw[a+40:m['end']])==w[9],'material key checksum')
    body=raw[m['block_offset']:m['end']]
    tail=raw[m['tail_offset']:m['end']]
    return w,body,tail

def key(raw,m,order):
    w,b,t=material(raw,m,order)
    return (w[2],w[6],w[10],b[:8] if order=='>' else b'',len(m['texture_ids']),t)

def native_material(raw,m,mapping):
    w,b,t=material(raw,m,'>');k=key(raw,m,'>')
    found=mapping.get(k,set());need(len(found)==1,'ambiguous native material')
    pclass,ptail=next(iter(found));ids=m['texture_ids']
    need((w[10]==SOURCE_EMISSIVE and pclass==PC_EMISSIVE and
          t==struct.pack('>3f',1.,1.,1.) and len(ids)==1) or
         (w[10]==SOURCE_COLLISION and pclass==PC_COLLISION and not ids and not t),
         'unsupported source material')
    body=struct.pack('<I',len(ids))+struct.pack('<%dI'%len(ids),*ids)+ptail
    cb=struct.pack('<I',pclass)+body
    return struct.pack('<10I',*w[:8],len(body),zlib.crc32(cb))+cb

def material_witnesses(pc,xb,pa,xa):
    p={};x={}
    for group,arc,order,dst,expected in ((pc,pa,'<',p,3762),(xb,xa,'>',x,11622)):
        count=0
        for k in group['Models']:
            r=evidence.record(arc,group['Models'],k)
            name,end,ms=surfaces(r,k,order,group['Textures'])
            for m in ms:material(r,m,order);count+=1
            dst[k]=(r,name,end,ms)
        need(count==expected,'material census')
    mapping=defaultdict(set);witnesses=[]
    for k in p.keys()&x.keys():
        pr,_,_,pm=p[k];xr,_,_,xm=x[k]
        for a in xm:
            aw,_,_=material(xr,a,'>')
            if aw[10] not in (SOURCE_EMISSIVE,SOURCE_COLLISION):continue
            for b in pm:
                bw,_,bt=material(pr,b,'<')
                if a['name'].lower()==b['name'].lower() and a['texture_ids']==b['texture_ids'] and aw[:8]==bw[:8]:
                    ak=key(xr,a,'>');mapping[ak].add((bw[10],bt));witnesses.append((pr,xr,b,a,ak))
    checked=0
    for pr,xr,b,a,ak in witnesses:
        if len(mapping[ak])!=1:continue
        if ak[2]==SOURCE_EMISSIVE and ak[-1]!=struct.pack('>3f',1.,1.,1.):continue
        c,t=next(iter(mapping[ak]))
        if c not in (PC_EMISSIVE,PC_COLLISION):continue
        need(native_material(xr,a,mapping)==pr[b['header_offset']:b['end']],'native material byte witness')
        checked+=1
    need(checked>=30,'native witness census')
    # Validate actual original PC world emissive declaration + white color.
    for model in (0x327e5e1f,0x438a5d41):
        pr,_,pe,pm=p[model];_,gs=read(pr,pe,'<',len(pm))
        found=0
        for g in gs:
            for m in g['meshes']:
                if pm[m['material_index']]['class_crc32']!=PC_EMISSIVE or m['declaration']!=PDECL.hex():continue
                nv=m['vertices'];need(m['source_stride']==32,'PC declaration stride')
                colors=np.ndarray((nv,4),dtype='u1',buffer=pr,offset=m['vertex_offset']+28,strides=(32,1))
                need(np.all(colors==255),'PC emissive color witness');found+=1
        need(found==1,'PC world declaration witness')
    return mapping,x

def serialize(raw,k,xb,target,mapping):
    name,start,ms=surfaces(raw,k,'>',xb['Textures'])
    end,gs=read(raw,start,'>',len(ms))
    z=raw.index(0,6)
    out=bytearray(b'\x01\0\0\0\0\0'+raw[6:z+2]+struct.pack('<I',len(ms)))
    for m in ms:
        need(all(t in target['Textures'] for t in m['texture_ids']),'target texture ownership')
        out.extend(m['name'].encode('ascii')+b'\0'+native_material(raw,m,mapping))
    out.extend(struct.pack('<fI',1.,len(gs)))
    for g in gs:
        aux=g['aux_words'];out.extend(struct.pack('<i6fIB',g['group_id'],*g['bounds'],0,len(aux)))
        out.extend(struct.pack('<%dI'%len(aux),*aux)+struct.pack('<I',len(g['meshes'])))
        for m in g['meshes']:
            material_id=m['material_index'];nv,ni=m['vertices'],m['indices'];vb=m['vertex_offset'];ib=m['index_offset']
            need(ms[material_id]['class_crc32']==SOURCE_EMISSIVE and m['declaration']==XDECL and
                 m['source_stride']==24 and not m['bone_palette'],'unwitnessed mesh declaration')
            idx=np.frombuffer(raw,dtype='>u2',count=ni,offset=ib)
            pos=np.ndarray((nv,3),dtype='>u4',buffer=raw,offset=vb,strides=(24,4))
            uv=np.ndarray((nv,4),dtype='>u2',buffer=raw,offset=vb+12,strides=(24,2))
            ordinal=np.ndarray((nv,),dtype='>f4',buffer=raw,offset=vb+20,strides=(24,))
            need(np.array_equal(ordinal,np.arange(nv)%16384) and np.all((uv&0x7c00)!=0x7c00),'ordinal/finite HALF witness')
            vals=uv.view('>f2').astype('<f4')
            need(np.array_equal(vals.astype('>f2').view('>u2'),uv),'source UV bits')
            vertices=np.empty((nv,8),dtype='<u4')
            vertices[:,:3]=pos.astype('<u4');vertices[:,3:7]=vals.view('<u4');vertices[:,7]=0xffffffff
            out.extend(struct.pack('<I3B',material_id,3,32,0)+PDECL+struct.pack('<II',ni,nv))
            out.extend(idx.astype('<u2').tobytes()+vertices.tobytes()+bytes(6))
    f,stats=footer(raw[end:],'>','<')
    need(footer(f,'<','>')==(raw[end:],stats),'footer roundtrip')
    out.extend(f);result=bytes(out)
    pn,ps,pm=surfaces(result,k,'<',target['Textures']);pe,pg=read(result,ps,'<',len(pm))
    need(pn==name and result[pe:]==f and len(pg)==len(gs) and
         [m['texture_ids'] for m in pm]==[m['texture_ids'] for m in ms],'native reparse')
    return result

def prepare(pc_index,pc_models,pc_metadata,xb_index,xb_models,xb_quickdatas,base,out):
    base,out=map(lambda p:Path(p).resolve(),(base,out));root=Path(__file__).resolve().parents[2]
    need(not out.exists() and root not in out.parents and out!=root,'private new output')
    data={n:Path(p).read_bytes() for n,p in (
      ('pc_index',pc_index),('pc_models',pc_models),('xb_index',xb_index),('xb_models',xb_models))}
    need(all(sha(b)==PINS[n] for n,b in data.items()),'original model identity')
    pc=evidence.groups(data['pc_index'],'<');xb=evidence.groups(data['xb_index'],'>')
    pa,xa=data['pc_models'],data['xb_models'];evidence.checked_arc(pa,pc['Models']);evidence.checked_arc(xa,xb['Models'])
    original={n:(base/n).read_bytes() for n in BASE};need(all(sha(b)==BASE[n] for n,b in original.items()),'base identity')
    target=dict(world.parse_index(original['index.ind']));mapping,x=material_witnesses(pc,xb,pa,xa)
    rows=dict(target['Models']);arc=original['MODELS.ARC'];end,names=world.parse_arc_footer(arc,rows)
    need(len(rows)==2105 and world.pack_arc_footer(rows,names,end)==arc[end:],'base model footer')
    result=bytearray(arc[:end]);records=[]
    for k,digest in sorted(TARGETS.items()):
        need(k not in rows,'existing resource')
        raw=x[k][0];payload=serialize(raw,k,xb,target,mapping)
        need(sha(payload)==digest,'native payload mismatch')
        name=payload[6:payload.index(0,6)];need(evidence.crc(name)==k,'model ID')
        rows[k]=(len(result),len(payload),0);names[k]=(name,bytes(8));result.extend(payload)
        records.append({'id':k,'name':name.decode('ascii'),'native_sha256':digest})
    directory=len(result);result.extend(world.pack_arc_footer(rows,names,directory));struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,rows)
    need(result[4:end]==arc[4:end] and len(rows)==2117,'base model preservation')
    target['Models']=rows
    md=Path(pc_metadata).read_bytes();qd=Path(xb_quickdatas).read_bytes()
    need(sha(md)==breakable.PINS['<'][2] and sha(qd)=='0fc4d0354772c0430a410d6d4ca242c5a9cd7dc4a33dcf9dad677ae820f2acbb','QuickData source identity')
    evidence.checked_arc(md,pc['QDMetadatas']);evidence.checked_arc(qd,xb['QuickDatas'])
    schemas={cl:breakable.schema(evidence.record(md,pc['QDMetadatas'],k),'<',cl) for cl,k in breakable.META.items()}
    xn=xbox_names(qd,xb['QuickDatas']);add={}
    for k,digest in BREAKABLES.items():
        need(k not in target['QuickDatas'],'existing QuickData')
        source=evidence.record(qd,xb['QuickDatas'],k)
        payload,refs,counts=breakable.convert(source,'>','<',xb,schemas)
        need(sha(payload)==digest and breakable.convert(payload,'<','>',target,schemas)==(source,refs,counts),'QuickData reference/roundtrip')
        add[k]=(xn[k],payload)
    qarc,index=pack_breakables(target,original['QUICKDAT.ARC'],add)
    files={'MODELS.ARC':bytes(result),'QUICKDAT.ARC':qarc,'index.ind':index}
    need({n:sha(b) for n,b in files.items()}==FINAL,'final generation identity')
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';stage.mkdir()
        for n,b in files.items():(stage/n).write_bytes(b)
        (stage/'report.json').write_text(json.dumps({'models':2117,'records':records,
            'direct_dependencies_resolved':130,'total_breakable_records':818,
            'runtime_verified':False,'installation_approved':False,'sha256':FINAL},indent=2)+'\n')
        stage.rename(out)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('pc-index','pc-models','pc-metadata','xb-index','xb-models','xb-quickdatas','base','out'):
        p.add_argument('--'+n,type=Path,required=True)
    prepare(**vars(p.parse_args()))
