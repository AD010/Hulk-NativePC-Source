#!/usr/bin/env python3
"""Restore Scuttle_Step while preserving original PC Scuttle_Motor byte semantics.
Only the pinned retail project pair is supported; no generic FEV VM claim.
"""
import argparse
import json
from pathlib import Path
import shutil
import struct
import tempfile
import zlib
from stage_pc_empty_fev import world, evidence, PINS, need, event, has_string, parse, XB_SOUND, XB_FEV
from stage_pc_fev_additions import BANK_NAME
from stage_pc_sound_events import waveform_paths
from stage_pc_adpcm_wavebanks import inspect, pcm_witness

BASE={'index.ind':'1b4e113856e47c74165187026e9eee65a3b73a9c8b7842017472657ea124a12c',
      'WAVEBANK.ARC':'7330cb2fd222431ca451295ea209f31f6674491e338786522d85cac17f0f07e1',
      'FMODPROJ.ARC':'ec21896fe53d4b69645aa5c41faccdcd57d7753ab76eafc3eb35b7318a662398',
      'SOUNDS.ARC':'1c3ad1a988dcffe35510946058dfe52ae9888adefcad14a79527ed180ea14a98'}
PROJECT=0x775fb2c0
BANK=0xd03e19cb
SOUND=0xec60816b
OLD=(0,2,5)
NEW=(1,3,4)


def bank_parts(raw,order):
    name,z,kind,entries=inspect(raw,BANK,order)
    fsb=raw[z+9:];n=len(entries)
    heads=[fsb[24+80*i:24+80*(i+1)] for i in range(n)]
    names=[h[2:32].split(b'\0',1)[0] for h in heads]
    need(kind==1 and len(names)==len(set(names)) and all(names),'Scuttle sample identities')
    return name,z,kind,entries,heads,names


def merge_bank(pc,xb,ffmpeg):
    p=bank_parts(pc,'<');x=bank_parts(xb,'>')
    need(p[:3]==x[:3] and len(p[3])==3 and len(x[3])==6,'Scuttle source bank inventory')
    need([(x[3][i],x[4][i]) for i in OLD]==list(zip(p[3],p[4])),'original PC sound/header changed')
    witnesses=[]
    for i in NEW:
        mode,samples,ls,le,data=x[3][i]
        need(mode==(0x500020,22050,1) and (ls,le)==(0,samples-1),'Scuttle step mode/loop')
        witnesses.append(pcm_witness(data,samples,22050,1,ffmpeg))
    order=OLD+NEW;heads=b''.join(x[4][i] for i in order);data=b''.join(x[3][i][4] for i in order)
    out=pc[:p[1]+9]+b'FSB3'+struct.pack('<5I',6,len(heads)+8,len(data),0x30001,0)+heads+bytes(8)+data
    native=bank_parts(out,'<')
    need(native[3]==[x[3][i] for i in order] and native[4]==[x[4][i] for i in order],'merged bank roundtrip')
    return out,witnesses,native[5],x[5]


def merge_project(pc,xb,names,source_names):
    label,z,refs=parse(xb,PROJECT,'>');need(len(pc)==1219 and len(xb)==1897 and len(refs)==6,'Scuttle project extent')
    native=bytearray(xb);struct.pack_into('<I',native,z+1,PROJECT)
    # All six ordinal offsets come from the existing FEV bank-name parser.
    # Its four declarations precede the actual sample references.
    matches=list(BANK_NAME.finditer(xb))[4:]
    need(len(matches)==6,'Scuttle reference count')
    for m,(bank,ordinal) in zip(matches,refs):
        need(bank==BANK and ordinal<len(source_names) and struct.unpack_from('<I',xb,m.end())[0]==ordinal,'Scuttle source ordinal')
        struct.pack_into('<I',native,m.end(),names.index(source_names[ordinal]))
    need(parse(native,PROJECT,'<')==(label,z,[(BANK,names.index(source_names[i])) for _,i in refs]),'Scuttle ordinal roundtrip')
    # The exact original PC event and sound definition survive projection.
    # Two authored counts increase from one to two, and the step event and
    # step sound definition occupy independently bounded inserted ranges.
    need(native[751:768]==b'\r\0\0\0Scuttle_Step\0' and native[1464:1481]==b'\r\0\0\0scuttle_step\0','Scuttle added record identity')
    projection=bytearray(native[:751]+native[1000:1464]+native[-4:])
    for at in (497,778):
        need(struct.unpack_from('<I',projection,at)[0]==2,'Scuttle record count');struct.pack_into('<I',projection,at,1)
    need(projection==pc,'existing PC FEV differs after removing only the added event/definition')
    return bytes(native)


def repack(raw,rows,key,name,payload,replace):
    end,names=world.parse_arc_footer(raw,rows);need((key in rows)==replace,'unexpected resource existence')
    if replace:need(names[key][0].upper()==name.upper(),'existing resource identity')
    else:names[key]=(name,bytes(8))
    result=bytearray(raw[:end]);new=dict(rows);new[key]=(len(result),len(payload),0);result.extend(payload)
    directory=len(result);result.extend(world.pack_arc_footer(new,names,directory));struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,new)
    need(result[4:end]==raw[4:end] and all(new[k]==v for k,v in rows.items() if k!=key) and evidence.record(result,new,key)==payload,'native archive repack')
    return bytes(result),new


def prepare(xb_index,xb_sound,xb_fev,xb_wave,base,out):
    paths=tuple(Path(p).resolve() for p in (xb_index,xb_sound,xb_fev,xb_wave,base,out));xb_index,xb_sound,xb_fev,xb_wave,base,out=paths
    root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,*paths[:-1])),'private new output required')
    ffmpeg=shutil.which('ffmpeg');need(ffmpeg is not None,'FFmpeg required')
    xi,xs,xf,xw=(p.read_bytes() for p in paths[:4]);need(tuple(map(world.hash256,(xi,xs,xf,xw)))==(PINS['xb_index'],XB_SOUND,XB_FEV,PINS['xb_arc']),'original USA inputs')
    raw={name:(base/'Data'/name).read_bytes() for name in BASE};need({n:world.hash256(v) for n,v in raw.items()}==BASE,'pinned audio generation')
    groups=world.parse_index(raw['index.ind']);g=dict(groups);x=evidence.groups(xi,'>')
    for arc,group in ((xs,'Sounds'),(xf,'FmodProjects'),(xw,'WaveBanks')):evidence.checked_arc(arc,x[group])
    pc_fev=evidence.record(raw['FMODPROJ.ARC'],g['FmodProjects'],PROJECT);xb_fev=evidence.record(xf,x['FmodProjects'],PROJECT)
    pc_bank=evidence.record(raw['WAVEBANK.ARC'],g['WaveBanks'],BANK);xb_bank=evidence.record(xw,x['WaveBanks'],BANK)
    bank,witnesses,names,source_names=merge_bank(pc_bank,xb_bank,ffmpeg);project=merge_project(pc_fev,xb_fev,names,source_names)
    sound=evidence.record(xs,x['Sounds'],SOUND);label,xml=event(sound,SOUND)
    paths=waveform_paths(xml);need(label=='Scuttle_Step' and has_string(project,label) and len(paths)==3 and all(has_string(project,v) for v in paths) and {v.rsplit('/',1)[-1].encode('ascii') for v in paths}==set(names[3:]),'Scuttle event waveform ownership')
    for group,filename,key,name,payload,replace in (
        ('WaveBanks','WAVEBANK.ARC',BANK,bank_parts(bank,'<')[0],bank,True),
        ('FmodProjects','FMODPROJ.ARC',PROJECT,parse(project,PROJECT,'<')[0],project,True),
        ('Sounds','SOUNDS.ARC',SOUND,label.lower().encode('ascii'),sound,False)):
        raw[filename],g[group]=repack(raw[filename],g[group],key,name,payload,replace)
    merged=[(n,g[n]) for n,_ in groups];raw['index.ind']=world.pack_index(merged);need(world.parse_index(raw['index.ind'])==merged and len(g['Sounds'])==1455,'merged index roundtrip')
    report={'format':'HulkPC-scuttle-sound-v1','files':{n:world.hash256(v) for n,v in raw.items()},'old_project_projection_byte_exact':True,'original_sample_ordinals_preserved':True,'new_pcm_witnesses':witnesses,'sounds':1455,'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';dst=stage/'Data';dst.mkdir(parents=True)
        for n,b in raw.items():(dst/n).write_bytes(b)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('xb-index','xb-sound','xb-fev','xb-wave','base','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.xb_index,a.xb_sound,a.xb_fev,a.xb_wave,a.base,a.out),indent=2))
