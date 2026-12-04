#!/usr/bin/env python3
"""Exact-source collision-only additions to the private Category 7 generation.

No visible meshes or projected materials. Every admitted collision shader
family has a whole-model original PC byte witness. The existing complete
footer codec validates and preserves authored collision data.
"""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import struct
import tempfile
from stage_pc_empty_models import world, evidence, PINS, need, sha
from audit_model_material_layout import surfaces
from model_mesh_groups import read
from model_octvol_codec import convert

SOURCE_CLASS=0x5dba1685
PC_CLASS=0xeeda7df3
BASE_INDEX='fcb9417966204842736271b0672a499bedcd329c6325d5333dd0c8a268f61cb7'
BASE_MODELS='64f1115ca06dbd8fea547d677b8184ccf193fc9dfa570306189b43a390f3e5d7'
FINAL_MODELS='07dccc82448ce923a18723cdbd55441d2ca1a828a724786c7a3ff0b8ade779c2'
FINAL_INDEX='2e04662e525b6e4f3ea12d5d9445e3d6a8469495ec18caa37bad6480958246e4'
WITNESSES=(0x7798fc52,0xd392a282,0xe57a599b)
TARGETS={
 0x0d007655:'32ad36b6a923ceecd38efe440e60a51259f0f08d61d8eb8e9c90edf69b32b0f2',
 0x30e00422:'16f15176d0dbfaa1020d9d75fa79bd8ed75d1edb809798a2173e557e78dc1812',
 0xa796a438:'f25d846f1d301b9c6d68cf57ac94e7fd774dfb3ddec3e40530ecaf6412942d24',
 0xda1a2313:'9509b693835f3751e3588071e01837d342607e1dbdabd87e95057300ebd615db',
 0xdf226f1c:'92300e2eb64bd01fea48260b613e0366d9627c3c488f3ab9cbf7d8c5ebdb0dda',
 0xf6877c6a:'55e69a867647fd8a08bb086701485bc77997d0dd70d13509cab485564035f3eb',
}

def material(raw,m,order):
    at=m['header_offset'];w=struct.unpack_from(order+'11I',raw,at)
    return w,raw[at+32:m['end']],raw[at+44:m['end']]

def key_for(w,body):
    return w[2],w[6],body

def serialize(raw,k,xb,pc,tail):
    name,start,ms=surfaces(raw,k,'>',xb['Textures'])
    end,gs=read(raw,start,'>',len(ms))
    need(len(ms)==1 and ms[0]['class_crc32']==SOURCE_CLASS and
         not ms[0]['texture_ids'] and all(not g['meshes'] for g in gs),'collision-only model')
    m=ms[0];w,_,body=material(raw,m,'>')
    need(body==bytes.fromhex('000000010000000000000000') and
         w[6] in (0,0x11000000),'authenticated material family')
    kind=raw[raw.index(0,6)+1:raw.index(0,6)+2]
    native=bytearray(b'\x01\0\0\0\0\0'+name.encode('ascii')+b'\0'+kind+struct.pack('<I',1))
    native.extend(m['name'].encode('ascii')+b'\0'+struct.pack('<8I',*w[:8])+tail)
    native.extend(struct.pack('<fI',1.,len(gs)))
    for g in gs:
        aux=g['aux_words'];native.extend(struct.pack('<i6fIB',g['group_id'],*g['bounds'],0,len(aux)))
        native.extend(struct.pack('<%dI'%len(aux),*aux));native.extend(bytes(4))
    f,stats=convert(raw[end:],'>','<')
    need(convert(f,'<','>')==(raw[end:],stats),'collision footer reverse roundtrip')
    native.extend(f);result=bytes(native)
    pn,ps,pm=surfaces(result,k,'<',pc['Textures']);pe,pg=read(result,ps,'<',len(pm))
    need(pn==name and len(pm)==1 and pm[0]['class_crc32']==PC_CLASS and
         not pm[0]['texture_ids'] and result[pe:]==f and
         [(g['group_id'],g['bounds'],g['aux_words']) for g in pg]==
         [(g['group_id'],g['bounds'],g['aux_words']) for g in gs] and
         all(not g['meshes'] for g in pg),'native model validation')
    return result

def prepare(pc_index,pc_models,xb_index,xb_models,base_index,base_models,out):
    paths={k:Path(v).resolve() for k,v in locals().copy().items() if k in
           ('pc_index','pc_models','xb_index','xb_models','base_index','base_models')}
    out=Path(out).resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=v and v not in out.parents and out not in v.parents
         for v in (root,*paths.values())),'new private output required')
    data={k:p.read_bytes() for k,p in paths.items()}
    need(all(sha(data[k])==PINS[k] for k in ('pc_index','pc_models','xb_index','xb_models')),'source identity')
    need(sha(data['base_index'])==BASE_INDEX and sha(data['base_models'])==BASE_MODELS,'base identity')
    pc=evidence.groups(data['pc_index'],'<');xb=evidence.groups(data['xb_index'],'>')
    pa,xa=data['pc_models'],data['xb_models']
    evidence.checked_arc(pa,pc['Models']);evidence.checked_arc(xa,xb['Models'])
    mapping=defaultdict(set)
    for k in pc['Models'].keys()&xb['Models'].keys():
        p=evidence.record(pa,pc['Models'],k);x=evidence.record(xa,xb['Models'],k)
        _,_,pm=surfaces(p,k,'<',pc['Textures']);_,_,xm=surfaces(x,k,'>',xb['Textures'])
        for a in xm:
            if a['class_crc32']!=SOURCE_CLASS:continue
            aw,_,ab=material(x,a,'>')
            for b in pm:
                if b['class_crc32']!=PC_CLASS or a['name'].lower()!=b['name'].lower():continue
                bw,bt,_=material(p,b,'<')
                if aw[:8]==bw[:8]:mapping[key_for(aw,ab)].add(bt)
    def native(k):
        raw=evidence.record(xa,xb['Models'],k);_,_,ms=surfaces(raw,k,'>',xb['Textures'])
        need(len(ms)==1,'single collision material')
        w,_,body=material(raw,ms[0],'>');tails=mapping[key_for(w,body)]
        need(len(tails)==1,'ambiguous native collision shader')
        return serialize(raw,k,xb,pc,next(iter(tails)))
    for k in WITNESSES:need(native(k)==evidence.record(pa,pc['Models'],k),'whole original PC witness')
    groups=world.parse_index(data['base_index']);rows=dict(dict(groups)['Models'])
    arc=data['base_models'];end,names=world.parse_arc_footer(arc,rows);result=bytearray(arc[:end])
    for k,digest in sorted(TARGETS.items()):
        need(k not in rows,'existing model ID')
        payload=native(k);need(sha(payload)==digest,'native payload identity')
        name=payload[6:payload.index(0,6)];need(evidence.crc(name)==k,'name ID')
        rows[k]=(len(result),len(payload),0);names[k]=(name,bytes(8));result.extend(payload)
    directory=len(result);result.extend(world.pack_arc_footer(rows,names,directory))
    struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,rows)
    index=world.pack_index([(n,rows if n=='Models' else r) for n,r in groups])
    need(len(rows)==2105 and sha(result)==FINAL_MODELS and sha(index)==FINAL_INDEX,'final identity')
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';stage.mkdir()
        (stage/'MODELS.ARC').write_bytes(result);(stage/'index.ind').write_bytes(index)
        (stage/'report.json').write_text(json.dumps({'models':2105,'added':6,'runtime_verified':False,
            'installation_approved':False,'files':{'MODELS.ARC':FINAL_MODELS,'index.ind':FINAL_INDEX}},indent=2)+'\n')
        stage.rename(out)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('pc-index','pc-models','xb-index','xb-models','base-index','base-models','out'):
        p.add_argument('--'+k,type=Path,required=True)
    prepare(**vars(p.parse_args()))
