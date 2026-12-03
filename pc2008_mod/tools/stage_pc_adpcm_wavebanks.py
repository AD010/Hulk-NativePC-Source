#!/usr/bin/env python3
"""Stage original Xbox IMA ADPCM FSB3 banks; preserve compressed data.
MS IMA WAV is an offline decoder witness, dropping the 65th decoded frame
per block (Xbox IMA uses 64 samples; see vgmstream decode_xbox_ima).
Not a live FMOD event or installation test.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
from extend_pc_mpeg_wavebanks import inspect, world, evidence, PINS, need

BASE_INDEX='da6ab2fc359c765a127d6cc3eb485407ffef0243bda82b7668ec7ba5f8c677c0'
BASE_ARC='15f4cda1f84b49267397a45952825d8b923d1ea8cc59bdd1038af27118d67710'
MODES={0x20402040:2,0x402020:1,0x500020:1}
TARGETS={0x1693c089:19,0x6ab77d6c:12,0x850442e8:21,0x8610687f:12,
         0x9c6e779e:15,0xae5385bc:8,0xbbd75699:20,0xc12dbaa0:22,
         0xd4810186:18,0xf37c4b30:20,0xfccc6839:15}


def blocks(data,samples,ch):
    need(ch in (1,2) and samples>0 and samples%64==0,'IMA block/sample count')
    size=36*ch;extent=samples//64*size
    need(len(data)==(extent+15)//16*16 and not any(data[extent:]),'IMA sample extent/alignment')
    for at in range(0,extent,size):
        for j in range(ch):
            _,step,reserved=struct.unpack_from('<hBB',data,at+4*j)
            need(step<=88 and reserved==0,'IMA block predictor')
            need(data[at+size-4*ch+4*j+3]>>4==0,'IMA unused nibble')
    return data[:extent]


def pcm_witness(data,samples,rate,ch,ffmpeg):
    need(4000<=rate<=48000 and samples<=rate*600,'IMA sample rate/duration')
    data=blocks(data,samples,ch);size=36*ch
    fmt=struct.pack('<HHIIHHHH',0x11,ch,rate,rate*size//65,size,4,2,65)
    body=b'WAVEfmt '+struct.pack('<I',len(fmt))+fmt+b'data'+struct.pack('<I',len(data))+data
    proc=subprocess.run([ffmpeg,'-v','error','-xerror','-f','wav','-i','pipe:0','-f','s16le','-acodec','pcm_s16le','pipe:1'],input=b'RIFF'+struct.pack('<I',len(body))+body,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=60)
    width=ch*2;stride=65*width;count=samples//64
    need(proc.returncode==0 and not proc.stderr and len(proc.stdout)==count*stride,'MS IMA decoder witness extent')
    digest=hashlib.sha256()
    for i in range(count):
        at=i*size;pcm=proc.stdout[i*stride:(i+1)*stride]
        predictor=b''.join(data[at+4*j:at+4*j+2] for j in range(ch))
        need(pcm[:width]==predictor,'decoded IMA predictor mismatch')
        digest.update(pcm[:64*width])
    return digest.hexdigest()


def convert(raw,key,ffmpeg):
    name,z,kind,entries=inspect(raw,key,'>');need(len(entries)==TARGETS[key],'IMA bank inventory')
    witnesses=[]
    for (mode,rate,ch),samples,ls,le,data in entries:
        need(MODES.get(mode)==ch and (ls,le)==(0,samples-1),'IMA mode/loop bounds')
        witnesses.append({'samples':samples,'rate':rate,'channels':ch,'mode':mode,'pcm_witness_sha256':pcm_witness(data,samples,rate,ch,ffmpeg)})
    native=raw[:z+1]+struct.pack('<II',key,kind)+raw[z+9:]
    need(inspect(native,key,'<')==(name,z,kind,entries) and native[z+9:]==raw[z+9:],'native IMA roundtrip')
    return name,native,witnesses


def prepare(pc_index,pc_arc,xb_index,xb_arc,base,out):
    paths=tuple(Path(p).resolve() for p in (pc_index,pc_arc,xb_index,xb_arc,base,out))
    pc_index,pc_arc,xb_index,xb_arc,base,out=paths;root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,*paths[:-1])),'private new output required')
    ffmpeg=shutil.which('ffmpeg');need(ffmpeg is not None,'FFmpeg required')
    pi,pc,xi,xb=(p.read_bytes() for p in paths[:4])
    need(tuple(map(world.hash256,(pi,pc,xi,xb)))==tuple(PINS[k] for k in ('pc_index','pc_arc','xb_index','xb_arc')),'original source identity')
    idx=(base/'Data/index.ind').read_bytes();arc=(base/'Data/WAVEBANK.ARC').read_bytes()
    need(world.hash256(idx)==BASE_INDEX and world.hash256(arc)==BASE_ARC,'pinned MPEG generation')
    original=dict(world.parse_index(pi));groups=world.parse_index(idx);rows=dict(dict(groups)['WaveBanks']);source=evidence.groups(xi,'>')['WaveBanks']
    end,names=world.parse_arc_footer(arc,rows);world.parse_arc_footer(pc,original['WaveBanks']);evidence.checked_arc(xb,source)
    need(len(rows)==428 and all(rows[k]==v for k,v in original['WaveBanks'].items()) and source.keys()-rows.keys()==set(TARGETS),'remaining wavebank inventory')
    pc_modes=Counter()
    for key in original['WaveBanks']:
        for (mode,rate,ch),samples,ls,le,data in inspect(evidence.record(pc,original['WaveBanks'],key),key,'<')[3]:
            if MODES.get(mode)==ch:pc_modes[mode]+=1
    need(pc_modes=={0x20402040:56,0x402020:41,0x500020:416},'original PC IMA mode witnesses')
    result=bytearray(arc[:end]);old_rows=dict(rows);records=[];total=0
    for key in sorted(TARGETS):
        raw=evidence.record(xb,source,key);name,payload,witnesses=convert(raw,key,ffmpeg)
        rows[key]=(len(result),len(payload),0);names[key]=(name,b'\0'*8);result.extend(payload);total+=len(witnesses)
        records.append({'id':key,'source_sha256':world.hash256(raw),'native_sha256':world.hash256(payload),'samples':witnesses})
    need(total==182 and len(rows)==439 and source.keys()<=rows.keys(),'complete Xbox wavebank ID inventory')
    directory=len(result);result.extend(world.pack_arc_footer(rows,names,directory));struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,rows)
    need(result[4:end]==arc[4:end] and all(rows[k]==v for k,v in old_rows.items()),'previous bank bytes/offsets changed')
    merged=[(g,rows if g=='WaveBanks' else r) for g,r in groups];index=world.pack_index(merged);need(world.parse_index(index)==merged,'index roundtrip')
    report={'format':'HulkPC-all-wavebank-ids-v1','total':len(rows),'additional_xbox_banks':54,'added_this_stage':11,'verified_adpcm_samples':total,'all_xbox_wavebank_ids_present':True,'shared_banks_preserved':True,'files':{'WAVEBANK.ARC':world.hash256(result),'index.ind':world.hash256(index)},'records':records,'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        (data/'WAVEBANK.ARC').write_bytes(result);(data/'index.ind').write_bytes(index)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return {k:v for k,v in report.items() if k!='records'}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('pc-index','pc-arc','xb-index','xb-arc','base','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.pc_index,a.pc_arc,a.xb_index,a.xb_arc,a.base,a.out),indent=2))
