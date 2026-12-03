#!/usr/bin/env python3
"""Add missing fmodmaster sample payloads without changing PC sample ordinals.
This stage does NOT replace fmodmaster FEV or claim live FMOD compatibility.
The original PC project still owns its six PC-only events.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
from stage_pc_scuttle_sound import world, evidence, PINS, need, repack
from stage_pc_adpcm_wavebanks import inspect, pcm_witness
from extend_pc_mpeg_wavebanks import frames, packet_stream

BASE={'index.ind':'1725ad0385faa012e68cf813907f28a4842cdc174b2ada017fe27ee636dfd025',
      'WAVEBANK.ARC':'9ace74b9fa9f7f34bcd6f3826b2fdea88ecff449b659c54290752c76a0f7bde1',
      'FMODPROJ.ARC':'d9edea9962f3a1284b02f76509664fb0e6a503e73644973b435491c9756a8514',
      'SOUNDS.ARC':'2f0938e098c05b3ebce2b91b25b77313e422b85de9bffb3e9b17e7a19302d921'}
TARGETS={0x3131f624:(570,588,17),0x4636c6b2:(151,162,11),0xa8706134:(156,157,1)}


def parts(raw,key,order):
    name,z,kind,entries=inspect(raw,key,order);fsb=raw[z+9:]
    heads=[fsb[24+80*i:24+80*(i+1)] for i in range(len(entries))]
    names=[h[2:32].split(b'\0',1)[0] for h in heads]
    need(all(names),'empty master sample identity')
    return name,z,kind,entries,heads,names


def witness(entry,ffmpeg):
    (mode,rate,ch),samples,ls,le,data=entry
    need(0<=ls<=le<samples and 4000<=rate<=48000 and samples<=rate*600,'master sample rate/loop')
    if mode in (0x500020,0x402020):
        need(ch==1,'master ADPCM channels')
        return pcm_witness(data,samples,rate,ch,ffmpeg)
    need((mode,rate,ch) in ((0x100240,22050,2),(0x2240,48000,2)),'master MPEG mode')
    if rate==48000:
        need(samples%1152==0 and len(data)==samples//1152*336 and all(data[i:i+3]==b'\xff\xfd\x74' for i in range(0,len(data),336)),'48 kHz frame layout')
        packets=[data[i:i+336] for i in range(0,len(data),336)]
    else:packets=frames(data,samples,rate,ch)
    proc=subprocess.run([ffmpeg,'-v','error','-xerror','-f','mpeg','-i','pipe:0','-f','s16le','-acodec','pcm_s16le','pipe:1'],input=packet_stream(packets),stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=60)
    need(proc.returncode==0 and not proc.stderr and len(proc.stdout)==samples*ch*2,'master MPEG PCM extent')
    return hashlib.sha256(proc.stdout).hexdigest()


def merge_bank(pc,xb,key,ffmpeg):
    p=parts(pc,key,'<');x=parts(xb,key,'>');old_count,source_count,added=TARGETS[key]
    need(p[:3]==x[:3] and len(p[3])==old_count and len(x[3])==source_count and len(set(p[5]))==old_count,'master bank inventory')
    additions=[i for i,n in enumerate(x[5]) if n not in p[5]]
    need(len(additions)==added and len({x[5][i] for i in additions})==added,'unique missing master names')
    records=[]
    for ordinal,i in enumerate(additions,old_count):
        entry=x[3][i];digest=witness(entry,ffmpeg)
        records.append({'name':x[5][i].decode('ascii'),'source_ordinal':i,'native_ordinal':ordinal,'pcm_sha256':digest,'source_payload_sha256':world.hash256(entry[4])})
    headers=p[4]+[x[4][i] for i in additions];entries=p[3]+[x[3][i] for i in additions]
    h=b''.join(headers);data=b''.join(e[4] for e in entries)
    result=pc[:p[1]+9]+b'FSB3'+struct.pack('<5I',len(entries),len(h)+8,len(data),0x30001,0)+h+bytes(8)+data
    native=parts(result,key,'<');need(native[3]==entries and native[4]==headers and native[5][:old_count]==p[5],'master bank roundtrip')
    return p[0],result,records


def prepare(xb_index,xb_wave,base,out):
    paths=tuple(Path(p).resolve() for p in (xb_index,xb_wave,base,out));xb_index,xb_wave,base,out=paths
    root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,*paths[:-1])),'private new output required')
    ffmpeg=shutil.which('ffmpeg');need(ffmpeg is not None,'FFmpeg required')
    xi,xw=(p.read_bytes() for p in paths[:2]);need((world.hash256(xi),world.hash256(xw))==(PINS['xb_index'],PINS['xb_arc']),'USA source identity')
    raw={name:(base/'Data'/name).read_bytes() for name in BASE};need({n:world.hash256(v) for n,v in raw.items()}==BASE,'pinned Scuttle audio generation')
    groups=world.parse_index(raw['index.ind']);g=dict(groups);source=evidence.groups(xi,'>')['WaveBanks'];evidence.checked_arc(xw,source)
    rows=g['WaveBanks'];arc=raw['WAVEBANK.ARC'];old_rows=dict(rows);end,_=world.parse_arc_footer(arc,rows);prefix=arc[4:end];records=[]
    for key in sorted(TARGETS):
        p=evidence.record(arc,rows,key);x=evidence.record(xw,source,key);name,payload,added=merge_bank(p,x,key,ffmpeg)
        arc,rows=repack(arc,rows,key,name,payload,True);records.extend({'bank':key,**v} for v in added)
    need(len(records)==29 and arc[4:end]==prefix and {k for k,v in old_rows.items() if rows[k]!=v}==set(TARGETS),'master redirect inventory')
    raw['WAVEBANK.ARC']=arc;g['WaveBanks']=rows;merged=[(n,g[n]) for n,_ in groups];raw['index.ind']=world.pack_index(merged);need(world.parse_index(raw['index.ind'])==merged,'master merged index roundtrip')
    report={'format':'HulkPC-master-wavebank-additions-v1','files':{n:world.hash256(v) for n,v in raw.items()},'added_samples':len(records),'records':records,'original_pc_sample_ordinals_preserved':True,'master_fev_replaced':False,'dataset_refresh_required':True,'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';dst=stage/'Data';dst.mkdir(parents=True)
        for n,b in raw.items():(dst/n).write_bytes(b)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return {k:v for k,v in report.items() if k!='records'}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('xb-index','xb-wave','base','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.xb_index,a.xb_wave,a.base,a.out),indent=2))
