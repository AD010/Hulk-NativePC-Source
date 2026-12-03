#!/usr/bin/env python3
"""Append three retail Xbox player-project FSB sample sets, retaining PC ordinals.
Source sample payloads are unchanged. FEV project/event merge is separate.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
from stage_pc_master_wavebanks import parts, world, evidence, PINS, need, repack
from extend_pc_mpeg_wavebanks import frames, packet_stream

BASE={'index.ind':'05bf3e1f85388eec734c018df40ce492756c25d614b79d09d837f6f20ea936c6',
      'WAVEBANK.ARC':'95b1e1d46400c2f01ef0a20750ac9789dabbf883dabf0ffbf9b520a0dca0f17c',
      'FMODPROJ.ARC':'d9edea9962f3a1284b02f76509664fb0e6a503e73644973b435491c9756a8514',
      'SOUNDS.ARC':'2f0938e098c05b3ebce2b91b25b77313e422b85de9bffb3e9b17e7a19302d921'}
TARGETS={0x1734151a:(21,24),0xa4a038d9:(24,20),0x79b80e5b:(3,21)}


def merge_bank(pc,xb,key,ffmpeg):
    p=parts(pc,key,'<');x=parts(xb,key,'>');old,new=TARGETS[key]
    need(p[:3]==x[:3] and len(p[3])==old and len(x[3])==new and
         len(set(p[5]+x[5]))==old+new,'disjoint original player samples')
    records=[]
    for i,(entry,name) in enumerate(zip(x[3],x[5])):
        (mode,rate,ch),samples,ls,le,data=entry
        need(mode in (0x100220,0x102220) and (rate,ch)==(22050,1) and
             (ls,le)==(0,samples-1),'original player MPEG format')
        packets=frames(data,samples,rate,ch)
        proc=subprocess.run([ffmpeg,'-v','error','-xerror','-f','mpeg','-i','pipe:0','-f','s16le','-acodec','pcm_s16le','pipe:1'],input=packet_stream(packets),stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=60)
        need(proc.returncode==0 and not proc.stderr and len(proc.stdout)==samples*2,'player MPEG PCM extent: '+name.decode('ascii'))
        records.append({'bank':key,'name':name.decode('ascii'),'source_ordinal':i,'native_ordinal':old+i,
                        'samples':samples,'pcm_sha256':hashlib.sha256(proc.stdout).hexdigest(),
                        'source_payload_sha256':world.hash256(data)})
    headers=p[4]+x[4];entries=p[3]+x[3]
    h=b''.join(headers);data=b''.join(e[4] for e in entries)
    result=pc[:p[1]+9]+b'FSB3'+struct.pack('<5I',old+new,len(h)+8,len(data),0x30001,0)+h+bytes(8)+data
    native=parts(result,key,'<')
    need(native[3]==entries and native[4]==headers and native[5]==p[5]+x[5],'player sample/header roundtrip')
    return p[0],result,records


def prepare(xb_index,xb_wave,base,out):
    paths=tuple(Path(p).resolve() for p in (xb_index,xb_wave,base,out));xb_index,xb_wave,base,out=paths
    root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,*paths[:-1])),'private new output required')
    ffmpeg=shutil.which('ffmpeg');need(ffmpeg is not None,'FFmpeg required')
    xi,xw=(p.read_bytes() for p in paths[:2]);need((world.hash256(xi),world.hash256(xw))==(PINS['xb_index'],PINS['xb_arc']),'USA source identity')
    raw={n:(base/'Data'/n).read_bytes() for n in BASE};need({n:world.hash256(v) for n,v in raw.items()}==BASE,'pinned master bank generation')
    groups=world.parse_index(raw['index.ind']);g=dict(groups);source=evidence.groups(xi,'>')['WaveBanks'];evidence.checked_arc(xw,source)
    rows=g['WaveBanks'];arc=raw['WAVEBANK.ARC'];old_rows=dict(rows);end,_=world.parse_arc_footer(arc,rows);prefix=arc[4:end];records=[]
    for key in sorted(TARGETS):
        name,payload,added=merge_bank(evidence.record(arc,rows,key),evidence.record(xw,source,key),key,ffmpeg)
        arc,rows=repack(arc,rows,key,name,payload,True);records.extend(added)
    need(len(records)==65 and arc[4:end]==prefix and {k for k,v in old_rows.items() if rows[k]!=v}==set(TARGETS),'player redirect inventory')
    raw['WAVEBANK.ARC']=arc;g['WaveBanks']=rows;merged=[(n,g[n]) for n,_ in groups];raw['index.ind']=world.pack_index(merged);need(world.parse_index(raw['index.ind'])==merged,'player merged index roundtrip')
    report={'format':'HulkPC-player-wavebank-additions-v1','files':{n:world.hash256(v) for n,v in raw.items()},'added_samples':len(records),'records':records,'original_sample_ordinals_preserved':True,'fev_projects_replaced':False,'runtime_verified':False,'installation_approved':False}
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
