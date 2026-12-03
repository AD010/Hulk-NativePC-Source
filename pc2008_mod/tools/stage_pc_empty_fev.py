#!/usr/bin/env python3
"""Append the original sample-free FEV and corresponding empty sound event.
This is a structural native candidate, not a live FMOD compatibility claim.
"""
import argparse
import json
from pathlib import Path
import shutil
import struct
import tempfile
from stage_pc_sound_events import world, evidence, PINS, need, event, has_string, parse, PC_SOUND, XB_SOUND, BANK_ARC, FEV_ARC
from stage_pc_fev_additions import XB_FEV

BASE_INDEX='499895de9131965abd81b53d08aacbfcb58e3701cc073527f22ae01399162224'
BASE_SOUND='60da068bba10c1b5cbf5fac521baa6bb4663f13b21227a79ee1963a6c4396da1'
PROJECT=0x3a90deb5
SOUND=0x83842b83


def empty_event(raw,key):
    name,root=event(raw,key)
    need([node.tag for node in root]==['parentproject','event','eventcategory'] and
         len(root.findall('./event/layer'))==1 and not root.findall('./event//sound') and
         not root.findall('.//waveform') and not root.findall('.//sounddef') and
         not root.findtext('event/usetemplate') and root.findtext('event/istemplate')=='No',
         'not an empty original event')
    return name


def append(raw,rows,key,name,payload):
    end,names=world.parse_arc_footer(raw,rows)
    need(key not in rows,'original resource would be replaced')
    result=bytearray(raw[:end]);new=dict(rows);new[key]=(len(result),len(payload),0);names[key]=(name,b'\0'*8)
    result.extend(payload);directory=len(result);result.extend(world.pack_arc_footer(new,names,directory));struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,new)
    need(result[4:end]==raw[4:end] and all(new[k]==v for k,v in rows.items()) and evidence.record(result,new,key)==payload,'append roundtrip')
    return bytes(result),new


def prepare(pc_index,pc_sound,xb_index,xb_sound,xb_fev,base,out):
    paths=tuple(Path(p).resolve() for p in (pc_index,pc_sound,xb_index,xb_sound,xb_fev,base,out));pc_index,pc_sound,xb_index,xb_sound,xb_fev,base,out=paths
    root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,*paths[:-1])),'private new output required')
    pi,pc,xi,xb,xf=(p.read_bytes() for p in paths[:5]);need(tuple(map(world.hash256,(pi,pc,xi,xb,xf)))==(PINS['pc_index'],PC_SOUND,PINS['xb_index'],XB_SOUND,XB_FEV),'original source identity')
    data=base/'Data';idx=(data/'index.ind').read_bytes();sa=(data/'SOUNDS.ARC').read_bytes();fa=(data/'FMODPROJ.ARC').read_bytes();wa=(data/'WAVEBANK.ARC').read_bytes()
    need(tuple(map(world.hash256,(idx,sa,fa,wa)))==(BASE_INDEX,BASE_SOUND,FEV_ARC,BANK_ARC),'pinned audio generation')
    p=dict(world.parse_index(pi));x=evidence.groups(xi,'>');groups=world.parse_index(idx);g=dict(groups)
    witnesses=[]
    for key in p['Sounds']:
        raw=evidence.record(pc,p['Sounds'],key)
        if b'<sounddef>' in raw:continue
        witnesses.append(empty_event(raw,key))
    need(len(witnesses)==12,'original empty event witnesses')
    source=evidence.record(xb,x['Sounds'],SOUND);name=empty_event(source,SOUND);need(name=='amb_bouy_bell','empty event identity')
    project=evidence.record(xf,x['FmodProjects'],PROJECT);label,z,refs=parse(project,PROJECT,'>')
    need(not refs and has_string(project,name) and b'.wav\0' not in project and b'.mp3\0' not in project,'empty project contains sample dependency')
    native=project[:z+1]+struct.pack('<I',PROJECT)+project[z+5:];need(parse(native,PROJECT,'<')==(label,z,refs),'native FEV roundtrip')
    sa,ss=append(sa,g['Sounds'],SOUND,name.encode('ascii'),source);fa,fs=append(fa,g['FmodProjects'],PROJECT,label,native)
    merged=[(n,ss if n=='Sounds' else fs if n=='FmodProjects' else r) for n,r in groups];index=world.pack_index(merged);need(world.parse_index(index)==merged and len(ss)==1454 and len(fs)==375 and x['FmodProjects'].keys()<=fs.keys(),'final index inventory')
    files={'SOUNDS.ARC':sa,'FMODPROJ.ARC':fa,'WAVEBANK.ARC':wa,'index.ind':index}
    report={'format':'HulkPC-all-audio-project-ids-v1','sounds':len(ss),'projects':len(fs),'banks':len(g['WaveBanks']),'original_empty_event_witnesses':len(witnesses),'files':{n:world.hash256(v) for n,v in files.items()},'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';dst=stage/'Data';dst.mkdir(parents=True)
        for n,b in files.items():(dst/n).write_bytes(b)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('pc-index','pc-sound','xb-index','xb-sound','xb-fev','base','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.pc_index,a.pc_sound,a.xb_index,a.xb_sound,a.xb_fev,a.base,a.out),indent=2))
