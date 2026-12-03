#!/usr/bin/env python3
"""Append original XML sound events with authenticated new FEV project witnesses.
Exact event and waveform strings prove project-level membership, not live
FMOD routing. Preserve existing PC events and original Xbox XML bytes.
"""
import argparse
import json
from pathlib import Path
import struct
import tempfile
import xml.etree.ElementTree as ET
import zlib
from stage_pc_fev_additions import world, evidence, PINS, need, TARGETS, parse, BANK_ARC

PC_SOUND='41b4193b1a14914b54f61aad84aa3ee078fa1422c9eb30e3e66ecf8f93cbbe42'
XB_SOUND='b104f3a3ae0c432e655e328417c649db8aaa2d243a02aba97dfa706505225479'
FEV_INDEX='6a6c649474fa02b7135f86b7cd0ef6166add8ab6fce23e0bd90dc56c61123b9f'
FEV_ARC='29ccf6200a013749ac0d47bcb9758f4e3ae8338c25632ca70dfb277b3eca53f2'


def has_string(raw,value):
    data=value.encode('ascii')+b'\0'
    return struct.pack('<I',len(data))+data in raw


def event(raw,key):
    need(0<len(raw)<=1<<20 and b'<!' not in raw,'sound XML extent/declaration')
    root=ET.fromstring(raw)
    name=root.findtext('event/name')
    need(root.tag=='soundproject' and len(root.findall('event'))==1 and name and
         zlib.crc32(name.upper().encode('ascii'))==key,'sound XML identity')
    return name,root


def waveform_paths(root):
    paths={(bank.tag,w.findtext('filename')) for bank in root if bank.tag in ('samples','streams') for w in bank.findall('waveform')}
    refs={(w.findtext('soundbankname'),w.findtext('filename')) for d in root.findall('sounddef') for w in d.findall('waveform')}
    names=[d.findtext('name') for d in root.findall('sounddef')]
    used={s.findtext('name') for s in root.findall('./event//sound')}
    need(paths and paths==refs and len(names)==len(set(names)) and set(names)==used and None not in used and
         all(path and path.isascii() for _,path in paths),'unresolved sound XML reference')
    return sorted({path for _,path in paths})


def prepare(pc_index,pc_sound,xb_index,xb_sound,fev,out):
    paths=tuple(Path(p).resolve() for p in (pc_index,pc_sound,xb_index,xb_sound,fev,out))
    pc_index,pc_sound,xb_index,xb_sound,fev,out=paths;root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,*paths[:-1])),'private new output required')
    pi,pc,xi,xb=(p.read_bytes() for p in paths[:4])
    need(tuple(map(world.hash256,(pi,pc,xi,xb)))==(PINS['pc_index'],PC_SOUND,PINS['xb_index'],XB_SOUND),'original source identity')
    data=fev/'Data';idx=(data/'index.ind').read_bytes();fa=(data/'FMODPROJ.ARC').read_bytes();wa=(data/'WAVEBANK.ARC').read_bytes()
    need(tuple(map(world.hash256,(idx,fa,wa)))==(FEV_INDEX,FEV_ARC,BANK_ARC),'pinned audio generation')
    p=dict(world.parse_index(pi));x=evidence.groups(xi,'>');groups=world.parse_index(idx);g=dict(groups)
    old=p['Sounds'];source=x['Sounds'];need(g['Sounds']==old and len(old)==1439 and len(source)==1507,'sound inventory')
    end,names=world.parse_arc_footer(pc,old);evidence.checked_arc(xb,source)
    world.parse_arc_footer(fa,g['FmodProjects']);world.parse_arc_footer(wa,g['WaveBanks'])
    projects={k:evidence.record(fa,g['FmodProjects'],k) for k in TARGETS}
    for k,raw in projects.items():
        _,_,refs=parse(raw,k,'<');need(len(refs)==TARGETS[k],'FEV sample witness drift')
    rows=dict(old);result=bytearray(pc[:end]);records=[];deferred=[]
    for k in sorted(source.keys()-old.keys()):
        raw=evidence.record(xb,source,k);name,xml=event(raw,k)
        owners=[key for key,proj in projects.items() if has_string(proj,name)]
        if not owners:deferred.append(k);continue
        need(len(owners)==1,'ambiguous new event project');owner=owners[0]
        waves=waveform_paths(xml)
        need(all(has_string(projects[owner],v) for v in waves),'event waveform absent from candidate FEV')
        rows[k]=(len(result),len(raw),0);names[k]=(name.lower().encode('ascii'),b'\0'*8);result.extend(raw)
        records.append({'id':k,'project':owner,'waveforms':len(waves),'source_sha256':world.hash256(raw)})
    need(len(records)==14 and len(deferred)==60,'sound addition inventory')
    directory=len(result);result.extend(world.pack_arc_footer(rows,names,directory));struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,rows)
    need(result[4:end]==pc[4:end] and all(rows[k]==v for k,v in old.items()),'original sound records changed')
    for r in records:
        k=r['id'];need(evidence.record(result,rows,k)==evidence.record(xb,source,k),'event payload drift')
    merged=[(name,rows if name=='Sounds' else rs) for name,rs in groups];index=world.pack_index(merged)
    need(world.parse_index(index)==merged,'index roundtrip')
    report={'format':'HulkPC-sound-event-additions-v1','total':len(rows),'added':len(records),'deferred':len(deferred),
            'waveform_strings':sum(r['waveforms'] for r in records),'files':{'SOUNDS.ARC':world.hash256(result),'index.ind':world.hash256(index),'FMODPROJ.ARC':FEV_ARC,'WAVEBANK.ARC':BANK_ARC},
            'records':records,'deferred_ids':deferred,'live_event_routing_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';dst=stage/'Data';dst.mkdir(parents=True)
        for n,b in (('SOUNDS.ARC',result),('index.ind',index),('FMODPROJ.ARC',fa),('WAVEBANK.ARC',wa)):(dst/n).write_bytes(b)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return {k:v for k,v in report.items() if k not in ('records','deferred_ids')}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('pc-index','pc-sound','xb-index','xb-sound','fev','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.pc_index,a.pc_sound,a.xb_index,a.xb_sound,a.fev,a.out),indent=2))
