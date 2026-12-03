#!/usr/bin/env python3
"""Stage original Xbox single-sample MPEG Layer II wavebanks for PC FMOD.
Only the source-proven 48 kHz stereo FSB3 family is admitted. Preserve the
compressed stream and inner FSB verbatim, translate the outer EoR fields.
Requires FFmpeg for offline PCM verification; never installs game resources.
"""
import argparse
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'bridge'/'tools'))
import build_hulk_pc_bridge as world
import audit_pc_world_witnesses as evidence

PINS={'pc_index':world.SHA256_PC_INDEX,
      'pc_arc':'11ab3f9598fbba98f5bc5bb97ccfef7f4d5140ea4d4e2768f4aa928970a019d8',
      'xb_index':'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
      'xb_arc':'f4cd0127cd51472813eb800b5b9bedddf09a98d4509606b17be664c62a930f8c'}
need=evidence.need


def inspect(raw,key,endian):
    z=raw.find(b'\0',0,240);name=raw[:z]
    need(z>4 and name.endswith(b'.fsb') and zlib.crc32(name[:-4].upper())==key,
         'wavebank name identity')
    need(z+9+24<=len(raw),'wavebank extent')
    owner,kind=struct.unpack_from(endian+'II',raw,z+1)
    need(owner==key and kind in (1,2),'wavebank owner/type')
    fsb=raw[z+9:];n,h,s,v,m=struct.unpack_from('<5I',fsb,4)
    need(fsb[:4]==b'FSB3' and (v,m)==(0x30001,0) and 0<n<=4096 and
         h==80*n+8 and 24+h+s==len(fsb),'FSB3 extent/version')
    if n!=1:return None
    samples,compressed,ls,le,flags,rate=struct.unpack_from('<6I',fsb,56)
    channels,=struct.unpack_from('<H',fsb,86)
    if (flags,rate,channels)!=(0x2240,48000,2):return None
    need(struct.unpack_from('<H',fsb,24)[0]==80 and not any(fsb[104:112]) and
         compressed==s and 0<samples<=48_000*600 and samples%1152==0,
         'MPEG single-sample header')
    data=fsb[112:]
    need(len(data)==samples//1152*336 and all(data[i:i+3]==b'\xff\xfd\x74' and
         data[i+3]>>6!=3 for i in range(0,len(data),336)), 'MPEG frame extent/header')
    return name[:-4],z,kind,samples,data


def convert(raw,key,ffmpeg):
    result=inspect(raw,key,'>')
    if result is None:return None
    name,z,kind,samples,data=result
    proc=subprocess.run([ffmpeg,'-v','error','-xerror','-f','mp3','-i','pipe:0',
        '-f','s16le','-acodec','pcm_s16le','pipe:1'],input=data,stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,timeout=60)
    need(proc.returncode==0 and not proc.stderr and len(proc.stdout)==samples*4,
         'MPEG decoding/sample count: %08x'%key)
    native=raw[:z+1]+struct.pack('<II',key,kind)+raw[z+9:]
    need(inspect(native,key,'<')==result and native[z+9:]==raw[z+9:], 'native bank roundtrip')
    return name,native,samples


def prepare(paths,out):
    out=Path(out).resolve();root=Path(__file__).resolve().parents[2]
    paths={k:Path(paths[k]).resolve() for k in PINS}
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents
                                  for p in (root,*paths.values())), 'private new output required')
    ffmpeg=shutil.which('ffmpeg');need(ffmpeg is not None,'FFmpeg required for offline validation')
    raw={k:p.read_bytes() for k,p in paths.items()}
    for k,pin in PINS.items():need(world.hash256(raw[k])==pin,'original source identity: '+k)
    groups=world.parse_index(raw['pc_index']);base=dict(groups)['WaveBanks'];xb=evidence.groups(raw['xb_index'],'>')['WaveBanks']
    pc,source=raw['pc_arc'],raw['xb_arc'];end,names=world.parse_arc_footer(pc,base)
    evidence.checked_arc(source,xb)
    need(len(base)==385 and len(xb)==387 and len(xb.keys()-base.keys())==54,'wavebank corpus drift')
    need(sum(inspect(evidence.record(pc,base,k),k,'<') is not None for k in base)==1,
         'PC MPEG format witness drift')
    rows=dict(base);result=bytearray(pc[:end]);added=[];skipped=[]
    for key in sorted(xb.keys()-base.keys()):
        data=evidence.record(source,xb,key);v=convert(data,key,ffmpeg)
        if v is None:skipped.append(key);continue
        name,payload,samples=v;rows[key]=(len(result),len(payload),0);names[key]=(name,b'\0'*8)
        result.extend(payload);added.append({'id':key,'samples':samples,'source_sha256':world.hash256(data),
            'native_sha256':world.hash256(payload)})
    need(len(added)==39 and len(skipped)==15,'verified MPEG bank census drift')
    directory=len(result);result.extend(world.pack_arc_footer(rows,names,directory));struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,rows)
    need(result[4:end]==pc[4:end] and all(rows[k]==v for k,v in base.items()),'original wavebank changed')
    merged=[(g,rows if g=='WaveBanks' else r) for g,r in groups];index=world.pack_index(merged)
    need(world.parse_index(index)==merged,'native wavebank index roundtrip')
    report={'format':'HulkPC-mpeg-wavebanks-candidate-v1','original':len(base),'added':len(added),
        'total':len(rows),'files':{'WAVEBANK.ARC':world.hash256(result),'index.ind':world.hash256(index)},
        'original_compressed_streams_preserved':True,'pcm_sample_counts_verified':True,
        'fmod_event_routing_verified':False,'runtime_verified':False,'installation_approved':False,
        'records':added,'unsupported_ids':skipped}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        (data/'WAVEBANK.ARC').write_bytes(result);(data/'index.ind').write_bytes(index)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return {k:v for k,v in report.items() if k not in ('records','unsupported_ids')}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in (*PINS,'out'):p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(vars(a),a.out),indent=2))
