#!/usr/bin/env python3
"""Private Category 10 Havok alias candidate for source-only BreakableData.

No original shared PC physics ID is overwritten. No installation or live
loader acceptance is implied. Reuse the existing typed codecs and inputs.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import struct
import tempfile
import zlib

import audit_pc_world_witnesses as ev
import breakable_codec as qd
import havok_codec as hk
import mopp_codec as mopp
from stage_hd_priority_generation import (need, sha, groups, packidx, record,
    footer, packfooter, decode_dataset)
from stage_category10_resources import PINS

XB_QD = '0fc4d0354772c0430a410d6d4ca242c5a9cd7dc4a33dcf9dad677ae820f2acbb'
OUTPUT = {
    'index.ind': '95915d2b9fa3ab050ba57806b0b2811f3d3d30206f85e5ee63619854342c82e7',
    'HAVOKS.ARC': '8c91cc8f038f4fab2db5c0ff473a8fa458f378fa0a542ab880ea04a02391ba5c',
    'QUICKDAT.ARC': '3ab31b75976422a49831ce6c9374532ac73682b2ea2fc219d6bc865540023b72',
}


def rekey_havok(payload, old_key, new_name):
    mark=payload.find(mopp.MAGIC,0,256)
    need(mark>11 and payload[:6]==bytes(6) and payload[mark-1]==1,'Havok envelope')
    old_name=payload[6:mark-5]
    need(old_name.endswith(b'\0') and zlib.crc32(old_name[:-1].upper())==old_key,'old Havok identity')
    need(isinstance(new_name,bytes) and 0<len(new_name)<=128 and all(32<=v<127 for v in new_name),'new Havok name')
    new_key=zlib.crc32(new_name.upper())
    need(new_key and new_key!=old_key,'new Havok key')
    pack=bytearray(payload[mark:])
    need(len(pack)==struct.unpack_from('<I',payload,mark-5)[0] and struct.unpack_from('<II',pack,8)==(old_key,5) and pack[16:20]==b'\x04\x01\x00\x01','native Havok header')
    struct.pack_into('<I',pack,8,new_key)
    return new_key,bytes(6)+new_name+b'\0'+struct.pack('<I',len(pack))+b'\1'+pack


def rebind_breakable_havoks(payload,aliases,source_groups,target_groups,schemas):
    original=qd.convert(payload,'<','>',source_groups,schemas)
    need(original is not None,'not BreakableData')
    need((48,b'havok',b'&u32',False) in schemas['Stage'],'original Stage havok field')
    h,d,fix,string=qd.envelope(payload,'<')
    out=bytearray(payload);changes=[]
    for at,t in sorted(fix.items()):
        if string(t)!=qd.PREFIX+b'Stage':continue
        pos=72+at+48;k=struct.unpack_from('<I',payload,pos)[0]
        if k not in aliases:continue
        key=aliases[k];need(key and key!=k and key in target_groups['Havoks'],'alias missing')
        struct.pack_into('<I',out,pos,key);changes.append((pos,k,key))
    need(changes,'no Havok remap')
    result=qd.convert(bytes(out),'<','>',target_groups,schemas)
    expected={(g,aliases.get(k,k) if g=='Havoks' else k) for g,k in original[1]}
    need(result is not None and result[1]==expected and result[2]==original[2],'modified dependency graph')
    undo=bytearray(out)
    for pos,k,_ in changes:struct.pack_into('<I',undo,pos,k)
    need(bytes(undo)==payload,'nonreference bytes changed')
    return bytes(out),changes


def append_selected(raw,rows,additions,replacements):
    end,names=footer(raw,rows);need(packfooter(rows,names,end)==raw[end:],'original footer roundtrip')
    new=dict(rows);out=bytearray(raw[:end])
    need(not set(additions)&set(rows) and set(replacements)<=set(rows) and not set(additions)&set(replacements),'archive edit sets')
    for k,(name,payload) in sorted(additions.items()):
        need(k and zlib.crc32(name.upper())==k and 0<len(payload)<=4<<20,'new record')
        names[k]=(name,bytes(8));new[k]=(len(out),len(payload),0);out+=payload
    for k,payload in sorted(replacements.items()):
        need(len(payload)==rows[k][1],'replacement must preserve size')
        # Keep old payload, update only the indexed offset.
        new[k]=(len(out),len(payload),0);out+=payload
    at=len(out);out+=packfooter(new,names,at);struct.pack_into('<I',out,0,at)
    footer(out,new)
    need(out[4:end]==raw[4:end] and all(new[k]==v for k,v in rows.items() if k not in replacements),'base payload or index changed')
    for k,(_,payload) in additions.items():need(record(out,new,k)==payload,'new readback')
    for k,payload in replacements.items():need(record(out,new,k)==payload,'replacement readback')
    return bytes(out),new


def build(exe,pc_index,pc_havoks,pc_metadata,xb_index,xb_havoks,xb_metadata,xb_quickdatas,base,out):
    root=Path(__file__).resolve().parents[2];out=out.resolve();base=base.resolve()
    need(not out.exists() and out!=root and root not in out.parents and out!=base and base not in out.parents and out not in base.parents,'fresh private output')
    need(not any((p/'HULK.EXE').exists() or (p/'Hulk.exe').exists() for p in out.parents),'not a game directory')
    pi,xi=pc_index.read_bytes(),xb_index.read_bytes()
    pmd,xmd,xq=pc_metadata.read_bytes(),xb_metadata.read_bytes(),xb_quickdatas.read_bytes()
    need((sha(pi),sha(xi),sha(pmd),sha(xmd),sha(xq))==
         (mopp.INDEX_SHA['<'],mopp.INDEX_SHA['>'],qd.PINS['<'][2],qd.PINS['>'][2],XB_QD),'original index/metadata/QuickData identity')
    pc=ev.groups(pi,'<');xb=ev.groups(xi,'>')
    pr,pa=hk.load(pc_index,pc_havoks,'<');xr,xa=hk.load(xb_index,xb_havoks,'>')
    need(pr==pc['Havoks'] and xr==xb['Havoks'],'physics index identity')
    for raw,g in ((pmd,pc['QDMetadatas']),(xmd,xb['QDMetadatas']),(xq,xb['QuickDatas'])):ev.checked_arc(raw,g)
    ps={cl:qd.schema(ev.record(pmd,pc['QDMetadatas'],key),'<',cl) for cl,key in qd.META.items()}
    xs={cl:qd.schema(ev.record(xmd,xb['QDMetadatas'],key),'>',cl) for cl,key in qd.META.items()}
    need(ps==xs,'original metadata mismatch')
    bi,ba,bq,ds=[(base/n).read_bytes() for n in ('index.ind','HAVOKS.ARC','QUICKDAT.ARC','DATASETS.ARC')]
    for n,b in zip(('index.ind','HAVOKS.ARC','QUICKDAT.ARC','DATASETS.ARC'),(bi,ba,bq,ds)):need(sha(b)==PINS[n],'base identity '+n)
    target=groups(bi)
    for raw,g in ((ba,'Havoks'),(bq,'QuickDatas'),(ds,'Datasets')):footer(raw,target[g])
    for g in ('Havoks','HavokMopps','PclEffects'):
        need(set(xb[g])<=set(target[g]),'missing source resource ID '+g)
    need(all(record(ba,target['Havoks'],k)==ev.record(pa,pr,k) for k in pr),'PC Havok payload changed')
    stats=Counter();affected={}
    for k in sorted(xb['QuickDatas']):
        raw=ev.record(xq,xb['QuickDatas'],k)
        try:h,d,fix,string=qd.envelope(raw,'>')
        except ValueError:continue
        if 0 not in fix or string(fix[0])!=qd.PREFIX+b'Data':continue
        payload,refs,counts=qd.convert(raw,'>','<',xb,ps)
        need(qd.convert(payload,'<','>',xb,ps)==(raw,refs,counts),'source QuickData roundtrip')
        stats['source']+=1
        if any(i not in target[g] for g,i in refs):continue
        stats['closed']+=1
        need(k in target['QuickDatas'],'closed source QuickData absent')
        if record(bq,target['QuickDatas'],k)!=payload:
            stats['preserved']+=1;continue
        stats['exact']+=1
        if k in pc['QuickDatas']:continue
        stats['source_only']+=1
        shared={i for g,i in refs if g=='Havoks' and i in pc[g]}
        if shared:affected[k]=(payload,shared)
    need(stats=={'source':818,'closed':162,'preserved':87,'exact':75,'source_only':43} and len(affected)==12,'source corpus')
    keys=set().union(*(s for _,s in affected.values()))
    need(len(keys)==20,'shared physics census')
    # Existing embedded PC records must not be silently superseded. The
    # selected source-only QuickData records do not occur inside DATASETS.
    embedded_qd=0;embedded_havok=0
    for k in target['Datasets']:
        _,data=decode_dataset(record(ds,target['Datasets'],k),target,k)
        for _,g,rs in data:
            if g=='QuickDatas':embedded_qd+=sum(i in affected for i,_ in rs)
            if g=='Havoks':embedded_havok+=sum(i in keys for i,_ in rs)
    need(embedded_qd==0 and embedded_havok==29,'embedded dependency census')
    reflection=hk.Reflection(exe.read_bytes());signatures={}
    for k in pr:
        raw=ev.record(pa,pr,k);payload,names,_=hk.convert(raw,k,'<','>',reflection)
        need(hk.convert(payload,k,'>','<',reflection,names)[0]==raw,'PC Havok roundtrip')
        for n,sig in names.items():
            need(signatures.get(n,sig)==sig,'PC class drift');signatures[n]=sig
    need(len(signatures)==75,'PC signature census')
    additions={};aliases={};objects=Counter()
    for k in sorted(keys):
        raw=ev.record(xa,xr,k)
        payload,names,counts=hk.convert(raw,k,'>','<',reflection,signatures)
        need(hk.convert(payload,k,'<','>',reflection,names)[0]==raw and payload!=record(ba,target['Havoks'],k),'shared Xbox physics identity')
        name=f'hulkpc_xbphys_{k:08x}'.encode('ascii')
        alias,converted=rekey_havok(payload,k,name)
        need(alias not in target['Havoks'] and alias not in additions,'alias collision')
        old_name=payload[6:payload.index(b'\0',6)]
        need(rekey_havok(converted,alias,old_name)==(k,payload),'alias reversibility')
        back,ns,_=hk.convert(converted,alias,'<','>',reflection,signatures)
        need(hk.convert(back,alias,'>','<',reflection,ns)[0]==converted,'alias typed roundtrip')
        additions[alias]=(name,converted);aliases[k]=alias;objects.update(counts)
    ha,hr=append_selected(ba,target['Havoks'],additions,{})
    new=dict(target);new['Havoks']=hr;replacements={};changes={}
    for k,(payload,shared) in affected.items():
        remapped,c=rebind_breakable_havoks(payload,aliases,target,new,ps)
        need({old for _,old,_ in c}==shared,'reference lanes')
        replacements[k]=remapped;changes[k]=c
    qa,new['QuickDatas']=append_selected(bq,target['QuickDatas'],{},replacements)
    index=packidx(new)
    need(not set(replacements)&set(pc['QuickDatas']) and len(hr)==1746 and
         objects['hkpRigidBody']==137 and sum(map(len,changes.values()))==21,'candidate counts')
    files={'index.ind':index,'HAVOKS.ARC':ha,'QUICKDAT.ARC':qa}
    need({n:sha(b) for n,b in files.items()}==OUTPUT,'candidate output pins')
    report=dict(format='HulkPC-category10-scoped-havok-alias-candidate-v1',
        base_index_sha256=sha(bi),source_records=818,direct_closed_records=162,
        exact_source_records_before=75,source_only_quickdata_records=43,modified_quickdata_records=12,
        new_havok_aliases=20,native_havok_records=1746,rigid_bodies_in_aliases=137,
        typed_stage_reference_rewrites=21,embedded_changed_quickdata=0,
        embedded_original_shared_havoks_preserved=29,
        aliases={f'{k:08x}':f'{v:08x}' for k,v in aliases.items()},
        records={f'{k:08x}':[[p,f'{i:08x}',f'{j:08x}'] for p,i,j in c] for k,c in changes.items()},
        files={n:dict(bytes=len(b),sha256=sha(b)) for n,b in files.items()},
        game_verified=False,installation_approved=False)
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';stage.mkdir()
        for n,b in files.items():(stage/n).write_bytes(b)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n')
        need(not out.exists(),'output already exists');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','pc-index','pc-havoks','pc-metadata','xb-index','xb-havoks','xb-metadata','xb-quickdatas','base','out'):
        p.add_argument('--'+n,type=Path,required=True)
    print(json.dumps(build(**vars(p.parse_args())),indent=2))
