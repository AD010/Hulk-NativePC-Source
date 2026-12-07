#!/usr/bin/env python3
"""Verify two existing destruction event routes through actual merged FEV/FSB.
No replacement of the original PC event mix and no claim of live playback.
"""
import argparse, hashlib, json, struct, subprocess, sys, xml.etree.ElementTree as ET, zlib
from pathlib import Path

def sha(b):return hashlib.sha256(b).hexdigest()
def require(ok,msg):
    if not ok:raise ValueError(msg)
def read(p,pin):
    b=p.read_bytes();require(sha(b)==pin,'SHA '+str(p));return b

def pcm(data,samples,rate):
    require(samples>0 and samples%64==0 and rate==22050,'sample count/rate')
    extent=samples//64*36;require(len(data)==(extent+15)//16*16 and not any(data[extent:]),'ADPCM alignment')
    data=data[:extent]
    require(all(data[i+2]<=88 and data[i+3]==0 and data[i+35]>>4==0 for i in range(0,len(data),36)),'ADPCM header/unused nibble')
    fmt=struct.pack('<HHIIHHHH',0x11,1,rate,rate*36//65,36,4,2,65)
    body=b'WAVEfmt '+struct.pack('<I',len(fmt))+fmt+b'data'+struct.pack('<I',len(data))+data
    proc=subprocess.run(['ffmpeg','-v','error','-xerror','-f','wav','-i','pipe:0','-f','s16le','-acodec','pcm_s16le','pipe:1'],input=b'RIFF'+struct.pack('<I',len(body))+body,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=20)
    require(proc.returncode==0 and not proc.stderr and len(proc.stdout)==samples//64*130,'IMA offline witness extent')
    require(all(proc.stdout[i//36*130:i//36*130+2]==data[i:i+2] for i in range(0,len(data),36)),'IMA predictor')
    return sha(b''.join(proc.stdout[i:i+128] for i in range(0,len(proc.stdout),130)))

def build(root,out):
    p=root/'phonebox393';f=p/'fmod74';sys.path[:0]=[str(root/'original'),str(f)];from reproduce_181 import groups,rec,pcfooter,xbfooter;from fev_v44_codec import parse_fev_full,list_events,pack_fev
    index=groups(read(p/'index.ind','1f236142e5e6612844f733e120bb1be75b0a25563521e4cfc362303bc2d35dc9'),'<')
    merged=groups(read(f/'index.ind','e7437710d0d3bb7d24f1a218f6378827349a5c18b3150288162bb0ef4c14b0db'),'<')
    require(all(index[k]==merged[k] for k in ('Sounds','FmodProjects','WaveBanks')),'audio index groups')
    sounds=read(f/'SOUNDS.ARC','1dac108dc883b13f01a22badec8f9425b1e882925e164180a4dfc2e0c9f9a1ca');projects=read(f/'FMODPROJ.ARC','6532a8909ec3ca3d6801426548703a6b618c2aa730f143bc86a81d458a7ba2c3');waves=read(f/'WAVEBANK.ARC','a3317cabe920749c91881479f90790189f9b145e700eaa5aaf6e5070765b8617')
    for k,a in [('Sounds',sounds),('FmodProjects',projects),('WaveBanks',waves)]:pcfooter(a,index[k])
    pc=groups((root/'original/indexPC.ind').read_bytes(),'<');xb=groups((root/'original/index(3).ind').read_bytes(),'>');ps=read(p/'SOUNDS(1).ARC','41b4193b1a14914b54f61aad84aa3ee078fa1422c9eb30e3e66ecf8f93cbbe42');xs=read(p/'SOUNDS.ARC','b104f3a3ae0c432e655e328417c649db8aaa2d243a02aba97dfa706505225479');pcfooter(ps,pc['Sounds']);xbfooter(xs,xb['Sounds'])
    project=rec(projects,index['FmodProjects'],0x7339bf19);end,pre,gs,defs=parse_fev_full(project);require(pack_fev(pre,gs,defs)==project,'FEV roundtrip')
    bank=rec(waves,index['WaveBanks'],0x3131f624);z=bank.index(0);require(bank[:z]==b'fmodmaster_preloadsamples_0.fsb' and struct.unpack_from('<I',bank,z+1)[0]==0x3131f624,'bank identity');at=z+9
    require(bank[at:at+4]==b'FSB3','FSB3 header');n,headers,size,version,flags=struct.unpack_from('<5I',bank,at+4);require((n,headers,version,flags)==(587,587*80+8,0x30001,0) and at+24+headers+size==len(bank),'FSB extent')
    require(not any(bank[at+24+80*n:at+24+headers]),'FSB padding');pos=at+24+headers;entries=[]
    for i in range(n):
        h=struct.unpack_from('<H30sIIIIIIHhHHffHh',bank,at+24+80*i);require(h[0]==80 and h[3]>0 and h[3]<=len(bank)-pos,'sample extent');entries.append((h,bank[pos:pos+h[3]]));pos+=h[3]
    require(pos==len(bank),'FSB sample extent')
    result=[];seen={};refs=0
    for k,name in [(0x0d8e5f8b,b'break_metal_glass_light'),(0xbdfbc40f,b'destruct_metal_box')]:
        a=rec(sounds,index['Sounds'],k);b=rec(xs,xb['Sounds'],k);require(a==rec(ps,pc['Sounds'],k) and zlib.crc32(name.upper())==k,'original PC sound identity')
        pcxml=ET.fromstring(a);xbxml=ET.fromstring(b);require(pcxml.findtext('event/name')==xbxml.findtext('event/name')==name.decode(),'XML event identity')
        def names(xml):return {x.text.encode().rsplit(b'/',1)[-1] for x in xml.iter('filename')}
        require(names(pcxml)==names(xbxml),'source/native sample names');matches=[(path,e) for path,e in list_events(gs) if e[0]==name];require(len(matches)==1 and matches[0][0]==(b'preload',),'FEV preload event identity');e=matches[0][1];actual=set();used=[]
        for _,i in e[2]:
            for path,bname,ordinal,dur,weight in defs[i][3]:
                require(bname==b'fmodmaster_preloadsamples_0' and 0<=ordinal<n,'FEV bank/ordinal');h,data=entries[ordinal];filename=path.rsplit(b'/',1)[-1];require(h[1].split(b'\0')[0]==filename and h[6] in (0x500020,0x502020) and h[7]==22050 and h[11]==1 and 0<=h[4]<=h[5]<h[2],'FSB sample identity/format');require(dur>0,'nonpositive authored duration');actual.add(filename);refs+=1;used.append(ordinal)
                if ordinal not in seen:seen[ordinal]={'ordinal':ordinal,'name':filename.decode(),'samples':h[2],'rate':h[7],'mode':hex(h[6]),'compressed_sha256':sha(data),'pcm_witness_sha256':pcm(data,h[2],h[7])}
        require(actual==names(pcxml),'XML/FEV sample inventory');result.append({'event':name.decode(),'id':f'{k:08x}','pc_xml_sha256':sha(a),'source_xml_sha256':sha(b),'project':'7339bf19','bank':'3131f624','reference_ordinals':used,'native_mix_retained':True})
    require(len(result)==2 and refs==25 and len(seen)==19,'phonebox audio census')
    report={'events':result,'reference_occurrences':refs,'unique_decoded_samples':len(seen),'samples':[seen[k] for k in sorted(seen)],'runtime_verified':False,'source_mix_equivalent':False,'dataset_preload_changed':False};out.write_text(json.dumps(report,indent=2)+'\n');print('2 original PC events, 25 FEV wave references, 19 unique FSB samples decoded')
if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--root',type=Path,required=True);ap.add_argument('--out',type=Path,required=True);a=ap.parse_args();build(a.root,a.out)
