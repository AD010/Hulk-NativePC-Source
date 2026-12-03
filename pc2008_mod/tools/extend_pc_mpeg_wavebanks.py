#!/usr/bin/env python3
"""Extend the pinned 424-bank PC generation with verified original MPEG banks.
Preserve FSB3 bytes including alignment; decode only complete MPEG frames.
No live FMOD event routing or installation approval is implied.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import zlib

from stage_pc_mpeg_wavebanks import world, evidence, PINS, need

BASE_INDEX='a9b9dfd850f9b5ea3b74a4e834bdd38042bab6d9649fee3ccea2df39bd928e5f'
BASE_ARC='67992fbc281198116467b52e0a34f8b519b827f7d62f22a19aac8fc447386067'
TARGETS={0x07638516:20,0x69ef9e57:3,0x977ef1d3:1,0xd954b52a:7}
FORMATS={(0x100220,22050,1),(0x102220,22050,1),(0x2240,44100,2),(0x2240,22050,2)}


def inspect(raw,key,order):
    z=raw.find(b'\0',1,240);name=raw[:z]
    need(z>4 and name.endswith(b'.fsb') and zlib.crc32(name[:-4].upper())==key and z+33<=len(raw),'bank identity')
    owner,kind=struct.unpack_from(order+'II',raw,z+1)
    need(owner==key and kind in (1,2),'bank owner/type')
    fsb=raw[z+9:];n,h,s,v,m=struct.unpack_from('<5I',fsb,4)
    need(fsb[:4]==b'FSB3' and (v,m)==(0x30001,0) and 0<n<=4096 and h==80*n+8 and 24+h+s==len(fsb),'FSB3 extent/version')
    need(not any(fsb[24+80*n:24+h]),'FSB3 header padding')
    at=24+h;entries=[]
    for i in range(n):
        b=24+80*i
        need(struct.unpack_from('<H',fsb,b)[0]==80,'sample header size')
        samples,size,ls,le,flags,rate=struct.unpack_from('<6I',fsb,b+32)
        channels,=struct.unpack_from('<H',fsb,b+62)
        need(size>0 and at+size<=len(fsb),'sample payload extent')
        entries.append(((flags,rate,channels),samples,ls,le,fsb[at:at+size]));at+=size
    need(at==len(fsb),'sample payload ownership')
    return name[:-4],z,kind,entries


def frames(data,samples,rate,channels):
    need(0<samples<=rate*600 and samples%1152==0,'MPEG sample count')
    need((rate,channels) in ((22050,1),(44100,2),(22050,2)),'MPEG family')
    sync,header,length=(0xf5,0x80,417) if rate==22050 else (0xfd,0x70,365)
    pos=0;packets=[]
    for _ in range(samples//1152):
        need(pos+4<=len(data),'MPEG truncated header')
        a,b,c,d=data[pos:pos+4]
        need(a==255 and b==sync and c in (header,header|2) and (d>>6==3)==(channels==1),'MPEG frame format')
        stop=pos+length+bool(c&2)
        need(stop<=len(data),'MPEG truncated frame')
        packets.append(data[pos:stop]);pos=stop
    need(len(data)-pos<16 and not any(data[pos:]),'MPEG nonzero or excessive alignment')
    return packets


def packet_stream(packets):
    # Explicit MPEG-2 PES boundaries prevent raw MPEG demux probing from
    # skipping valid initial frames. This wrapper is for verification only.
    return b''.join(b'\0\0\x01\xc0'+struct.pack('>H',len(frame)+3)+b'\x80\0\0'+frame for frame in packets)


def convert(raw,key,ffmpeg):
    name,z,kind,entries=inspect(raw,key,'>')
    need(len(entries)==TARGETS[key],'original target sample count')
    for mode,samples,ls,le,data in entries:
        need(mode in FORMATS and (ls,le)==(0,samples-1),'sample mode/loop bounds')
        _,rate,channels=mode
        payload=packet_stream(frames(data,samples,rate,channels))
        proc=subprocess.run([ffmpeg,'-v','error','-xerror','-f','mpeg','-i','pipe:0','-f','s16le','-acodec','pcm_s16le','pipe:1'],input=payload,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=60)
        need(proc.returncode==0 and not proc.stderr and len(proc.stdout)==samples*channels*2,'MPEG PCM validation: %08x'%key)
    native=raw[:z+1]+struct.pack('<II',key,kind)+raw[z+9:]
    need(inspect(native,key,'<')==(name,z,kind,entries),'native bank roundtrip')
    return name,native,len(entries)


def prepare(pc_index,pc_arc,xb_index,xb_arc,base,out):
    paths=tuple(Path(p).resolve() for p in (pc_index,pc_arc,xb_index,xb_arc,base,out))
    pc_index,pc_arc,xb_index,xb_arc,base,out=paths;root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,*paths[:-1])),'private new output required')
    ffmpeg=shutil.which('ffmpeg');need(ffmpeg is not None,'FFmpeg required')
    pi,pc,xi,xb=(p.read_bytes() for p in paths[:4])
    need(tuple(map(world.hash256,(pi,pc,xi,xb)))==tuple(PINS[k] for k in ('pc_index','pc_arc','xb_index','xb_arc')),'original source identity')
    idx=(base/'Data/index.ind').read_bytes();arc=(base/'Data/WAVEBANK.ARC').read_bytes()
    need(world.hash256(idx)==BASE_INDEX and world.hash256(arc)==BASE_ARC,'base wavebank generation identity')
    original=dict(world.parse_index(pi));groups=world.parse_index(idx);rows=dict(dict(groups)['WaveBanks']);source=evidence.groups(xi,'>')['WaveBanks']
    end,names=world.parse_arc_footer(arc,rows);world.parse_arc_footer(pc,original['WaveBanks']);evidence.checked_arc(xb,source)
    need(len(rows)==424 and all(rows[k]==v for k,v in original['WaveBanks'].items()) and not set(TARGETS)&rows.keys(),'base inventory')
    witnesses=Counter()
    for key in original['WaveBanks']:
        _,_,_,entries=inspect(evidence.record(pc,original['WaveBanks'],key),key,'<')
        for mode,_,_,_,data in entries:
            if mode in FORMATS:witnesses[mode]+=1
    # The original PC uses the same 22.05 kHz modes and 44.1 kHz stereo
    # family is separately verified by decoding, not a live FMOD test.
    need(witnesses[(0x100220,22050,1)]==306 and witnesses[(0x102220,22050,1)]==34 and witnesses[(0x2240,22050,2)]==180,'original PC MPEG witness count')
    result=bytearray(arc[:end]);old_rows=dict(rows);records=[]
    for key in sorted(TARGETS):
        raw=evidence.record(xb,source,key);name,payload,count=convert(raw,key,ffmpeg)
        rows[key]=(len(result),len(payload),0);names[key]=(name,b'\0'*8);result.extend(payload)
        records.append({'id':key,'samples_in_bank':count,'source_sha256':world.hash256(raw),'native_sha256':world.hash256(payload)})
    directory=len(result);result.extend(world.pack_arc_footer(rows,names,directory));struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,rows)
    need(result[4:end]==arc[4:end] and all(rows[k]==v for k,v in old_rows.items()),'previous bank bytes/offsets changed')
    merged=[(g,rows if g=='WaveBanks' else r) for g,r in groups];index=world.pack_index(merged);need(world.parse_index(index)==merged,'index roundtrip')
    report={'format':'HulkPC-extended-mpeg-wavebanks-v1','total':len(rows),'added_this_stage':len(records),'additional_xbox_banks':len(rows)-385,'verified_samples':sum(r['samples_in_bank'] for r in records),'files':{'WAVEBANK.ARC':world.hash256(result),'index.ind':world.hash256(index)},'records':records,'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        (data/'WAVEBANK.ARC').write_bytes(result);(data/'index.ind').write_bytes(index)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('pc-index','pc-arc','xb-index','xb-arc','base','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.pc_index,a.pc_arc,a.xb_index,a.xb_arc,a.base,a.out),indent=2))
