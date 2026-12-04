#!/usr/bin/env python3
"""Decode original USA authored material slots using the mapped PPC reader.

HSM3WIR2 is a private source bank, not proof of a live D3D9 pass.
No resource IDs are pointers. Unauthored slots (including matrices, dynamic
outline/blend values and lighting) remain absent. Extra typed words are
preserved as bits, not cast to float. Do not install this bank automatically.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import struct
import sys
import zlib

from audit_model_material_layout import PINS, need, sha, surfaces, evidence
from audit_xbox_shader_registrations import XEX, IMAGE, BASE, constructors
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'bridge'/'tools'))
from sm3_effect_tail_layout import decode_tail, encode_tail

KEYS=('xb_index','xb_models','xb_effects','xb_xex','xb_image')
READER=0x82642708
READER_END=0x82642a84
READER_SHA='cf866d27a0e0cbdd6228c9eae508ec0e27ba8dc6d96010b54eb3cf06e76d9681'
MATERIAL_VTABLE=0x8206b514
MAGIC=b'HSM3WIR2'
ROW=struct.Struct('<10I')
FIELD=struct.Struct('<9I')
COUNTS={'surfaces':11622,'authored_slots':79322,'texture_slots':42357,
        'numeric_slots':36212,'extra_slots':753,'numeric_words':53481}


def effect_schema(raw,key):
    def name_at(at):
        end=raw.find(b'\0',at,min(len(raw),at+257))
        need(end>at,'effect name extent')
        return raw[at:end],end+1
    name,at=name_at(0)
    need(zlib.crc32(name.upper())==key and at+14<=len(raw),'effect identity')
    header=raw[at:at+14];at+=14
    h=struct.unpack('>6B4H',header)
    need(h[0]==h[1]==h[2]==h[5] and h[3]==3,'effect counts')
    for i in range(h[0]):
        label,at=name_at(at)
        need(at+13<=len(raw),'technique extent')
        f=struct.unpack_from('>IHH5B',raw,at);at+=13
        need(f[0]==zlib.crc32(label) and f[3:6]==(i,i,i),'technique identity')
    for _ in range(2*h[0]):
        _,at=name_at(at)
        need(at+4<=len(raw),'program extent')
        n,=struct.unpack_from('>I',raw,at);at+=4
        need(0<n<=len(raw)-at,'program size');at+=n
    tail=decode_tail(raw[at:],header,'>')
    need(encode_tail(tail,header,'>')==raw[at:],'effect tail roundtrip')
    groups=tail['parameter_groups']
    need([g[0][0] for g in groups]==[0,1,2],'effect parameter groups')
    d,h,v=groups[1]
    return name,d,[x[0] for x in h],[x[0] for x in v]


def slot_plan(d,hashes,encoded):
    # Reader 82642708: three header words, texture IDs, then 4/3/2/1
    # numeric lanes and two additional one-word groups (+14 then +13).
    # Serialized starts d[14:18] agree with the parameter's encoded slot.
    slots=d[2]//16
    need(d[0]==1 and d[2]%16==0 and slots<=512 and
         len(hashes)==len(encoded)==d[1] and len(set(hashes))==len(hashes),'parameter descriptor')
    sm={v&511:(h,v) for h,v in zip(hashes,encoded)}
    need(len(sm)==len(encoded) and all(s<slots for s in sm),'encoded parameter slots')
    out=[]
    def add(s,width,kind,typ):
        need(s in sm and sm[s][1]>>16==typ,'authored parameter type/slot')
        h,v=sm[s];out.append((s,kind,width,h,v))
    s=d[14]
    for width,count,typ in zip((4,3,2,1),d[3:7],(0x328,0x226,0x124,0x22)):
        for _ in range(count):
            add(s,width,0,typ);s+=1
    for i in range(d[7]):add(d[15]+i,1,1,0x2a)
    for start,count,typ in ((d[17],d[9],0x2e),(d[16],d[8],0x2c)):
        for i in range(count):add(start+i,1,2,typ)
    need(len({v[0] for v in out})==len(out),'overlapping authored slots')
    return slots,out


def decode_body(body,plan,nt):
    need(len(body)>=12 and len(body)%4==0,'material wire extent')
    a,b,n=struct.unpack_from('>3I',body)
    need(n==nt==sum(kind==1 for _,kind,_,_,_ in plan) and 12+4*n<=len(body),'texture count')
    ti=12;pos=12+4*n;out=[]
    for s,k,w,h,v in plan:
        off=ti if k==1 else pos
        need(off+4*w<=len(body),'material field extent')
        words=struct.unpack_from('>'+'I'*w,body,off)
        if k==1:ti+=4*w
        else:pos+=4*w
        out.append((s,k,w,h,v,*words,*([0]*(4-w))))
    need(ti==12+4*n and pos==len(body),'unconsumed material fields')
    rebuilt=struct.pack('>3I',a,b,n)
    for kind_is_texture in (True,False):
        for _,k,w,_,_,*words in out:
            if (k==1)==kind_is_texture:rebuilt+=struct.pack('>'+'I'*w,*words[:w])
    need(rebuilt==body,'authored material roundtrip')
    return a,b,out


def build(raw):
    pins={**{k:PINS[k] for k in KEYS[:3]},'xb_xex':XEX,'xb_image':IMAGE}
    need(all(sha(raw[k])==pins[k] for k in KEYS),'original USA source identity')
    image=raw['xb_image']
    need(sha(image[READER-BASE:READER_END-BASE])==READER_SHA and
         struct.unpack_from('>I',image,MATERIAL_VTABLE-BASE+28)[0]==READER,'mapped material reader identity')
    g=evidence.groups(raw['xb_index'],'>');ma=raw['xb_models'];ea=raw['xb_effects']
    evidence.checked_arc(ma,g['Models']);evidence.checked_arc(ea,g['ShaderEffects'])
    reg=constructors(image);schemas={};classes=Counter();stats=Counter();out=bytearray()
    for key in sorted(g['Models']):
        model=evidence.record(ma,g['Models'],key)
        _,_,rows=surfaces(model,key,'>',g['Textures'])
        for row in rows:
            cid=row['class_crc32'];mkey=row['material_key']
            need(len(reg[cid])==1,'unresolved shader class')
            registration=reg[cid][0];effect_name=registration['effect'].encode('ascii')
            eid=zlib.crc32(effect_name.upper())
            if eid not in schemas:
                need(eid in g['ShaderEffects'],'missing original shader effect')
                name,d,hs,enc=effect_schema(evidence.record(ea,g['ShaderEffects'],eid),eid)
                need(name==effect_name,'constructor effect mismatch')
                schemas[eid]=slot_plan(d,hs,enc)
            slots,plan=schemas[eid]
            body=model[row['block_offset']:row['end']]
            need(zlib.crc32(struct.pack('>I',cid)+body)==mkey,'material CRC mismatch')
            a,b,fields=decode_body(body,plan,len(row['texture_ids']))
            need([f[5] for f in fields if f[1]==1]==row['texture_ids'],'texture ownership mismatch')
            out.extend(ROW.pack(key,row['ordinal'],cid,eid,mkey,slots,a,b,len(fields),len(row['texture_ids'])))
            for field in fields:out.extend(FIELD.pack(*field))
            classes[cid]+=1
            stats.update(surfaces=1,authored_slots=len(fields),texture_slots=len(row['texture_ids']),
                         numeric_slots=sum(f[1]==0 for f in fields),extra_slots=sum(f[1]==2 for f in fields),
                         numeric_words=sum(f[2] for f in fields if f[1]==0))
    need(dict(stats)==COUNTS and len(classes)==len(schemas)==77,'original material census')
    payload=struct.pack('<8sII',MAGIC,2,stats['surfaces'])+out
    return bytes(payload),dict(format='HulkPC-authored-material-wire-v2',source_pins=pins,
        reader_va=READER,reader_sha256=READER_SHA,material_vtable_va=MATERIAL_VTABLE,
        classes=len(classes),effects=len(schemas),counts=dict(stats),bank_sha256=sha(payload),
        full_draw_verified=False,runtime_verified=False,installation_approved=False)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in KEYS:p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    p.add_argument('--out',type=Path,required=True);a=p.parse_args();out=a.out.resolve()
    root=Path(__file__).resolve().parents[2];inputs=[getattr(a,k).resolve() for k in KEYS]
    report=out.with_suffix(out.suffix+'.json')
    need(not out.exists() and not report.exists() and out!=root and root not in out.parents and
         all(out!=v and report!=v and v not in out.parents and out not in v.parents for v in inputs),'private output required')
    bank,info=build({k:getattr(a,k).read_bytes() for k in KEYS})
    out.parent.mkdir(parents=True,exist_ok=True)
    with out.open('xb') as f:f.write(bank)
    with report.open('x',encoding='utf-8') as f:json.dump(info,f,indent=2);f.write('\n')
    print(json.dumps(info,indent=2))
