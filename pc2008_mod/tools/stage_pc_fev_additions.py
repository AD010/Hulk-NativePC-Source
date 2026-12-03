#!/usr/bin/env python3
"""Stage missing original FEV1 projects with exact native FSB sample witnesses.
The four declared bank names are not necessarily loaded banks. Verify actual
length-prefixed sample references separately. Preserve shared PC projects;
opaque FEV body is retained verbatim, not a complete event VM parser.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import struct
import tempfile
import zlib
from extend_pc_mpeg_wavebanks import inspect, world, evidence, PINS, need

PC_FEV='808024cd0a6953dae8f9ec797a3cd18d7f13b570cef0dc2b9d16a8ceecbb0901'
XB_FEV='133a9d3e19664b8ddc9174c5fa869d0b7f01da6611490d18502d28101b320956'
BANK_INDEX='3ab5b7a1551bad4df9ef8dea3d52eb156afad6d4f4f3d9324a0a6ebf444be190'
BANK_ARC='7330cb2fd222431ca451295ea209f31f6674491e338786522d85cac17f0f07e1'
TARGETS={0x1f9925d1:3,0x7263ccfb:15,0xf05b4eef:20}
BANK_NAME=re.compile(rb'[A-Za-z0-9_]+_(?:preloadsamples|streams)_[0-9]+\x00')
SUFFIXES=(b'_streams_0',b'_preloadsamples_0',b'_preloadsamples_1',b'_preloadsamples_2')


def parse(raw,key,order):
    z=raw.find(b'\0',1,240);name=raw[1:z];at=z+5
    need(z>1 and raw[0]==1 and at+12<=len(raw) and zlib.crc32(name.upper())==key and struct.unpack_from(order+'I',raw,z+1)[0]==key,'FEV project identity')
    s=raw[at:];need(s[:8]==b'FEV1\0\0,\0','FEV version')
    q=8
    def string():
        nonlocal q
        need(q+4<=len(s),'FEV string length extent');n,=struct.unpack_from('<I',s,q);q+=4
        need(1<n<=240 and q+n<=len(s),'FEV string extent')
        value=s[q:q+n];q+=n
        need(value[-1:]==b'\0' and b'\0' not in value[:-1],'FEV string terminator')
        return value
    need(string()==name+b'\0' and q+12<=len(s) and struct.unpack_from('<3I',s,q)==(4,128,32),'FEV name/header');q+=12
    names=[]
    for i,suffix in enumerate(SUFFIXES):
        value=string();need(value==name+suffix+b'\0','FEV declared bank name');names.append(value)
        if i!=3:
            need(q+8<=len(s) and struct.unpack_from('<II',s,q)==(512,64 if i==0 else 32),'FEV bank descriptor');q+=8
    refs=[]
    for match in BANK_NAME.finditer(s,q):
        value=match[0];pos=match.start();end=match.end()
        need(pos>=q+4 and end+8<=len(s) and struct.unpack_from('<I',s,pos-4)[0]==len(value) and value in names,'FEV bank reference extent/owner')
        ordinal,=struct.unpack_from('<I',s,end)
        refs.append((zlib.crc32(value[:-1].upper()),ordinal))
    return name,z,refs


def census(arc,rows,order,counts):
    stats=Counter();parsed={}
    for key in rows:
        raw=evidence.record(arc,rows,key);name,z,refs=parse(raw,key,order);parsed[key]=(name,z,refs)
        stats['projects']+=1;stats['references']+=len(refs);stats['without_refs']+=not refs
        for bank,ordinal in refs:
            stats['resolved']+=bank in counts and ordinal<counts[bank]
            stats['unresolved']+=bank not in counts or ordinal>=counts[bank]
    return parsed,dict(stats)


def prepare(pc_index,pc_fev,pc_wave,xb_index,xb_fev,xb_wave,banks,out):
    paths=tuple(Path(p).resolve() for p in (pc_index,pc_fev,pc_wave,xb_index,xb_fev,xb_wave,banks,out))
    pc_index,pc_fev,pc_wave,xb_index,xb_fev,xb_wave,banks,out=paths;root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,*paths[:-1])),'private new output required')
    pi,pf,pw,xi,xf,xw=(p.read_bytes() for p in paths[:6])
    need(tuple(map(world.hash256,(pi,pf,pw,xi,xf,xw)))==(PINS['pc_index'],PC_FEV,PINS['pc_arc'],PINS['xb_index'],XB_FEV,PINS['xb_arc']),'original source identity')
    idx=(banks/'Data/index.ind').read_bytes();ba=(banks/'Data/WAVEBANK.ARC').read_bytes()
    need(world.hash256(idx)==BANK_INDEX and world.hash256(ba)==BANK_ARC,'complete bank generation identity')
    pg=world.parse_index(pi);p=dict(pg);x=evidence.groups(xi,'>');groups=world.parse_index(idx);b=dict(groups)
    end,names=world.parse_arc_footer(pf,p['FmodProjects']);world.parse_arc_footer(pw,p['WaveBanks']);world.parse_arc_footer(ba,b['WaveBanks']);evidence.checked_arc(xf,x['FmodProjects']);evidence.checked_arc(xw,x['WaveBanks'])
    def sample_counts(arc,rows,order):return {k:len(inspect(evidence.record(arc,rows,k),k,order)[3]) for k in rows}
    pc_counts=sample_counts(pw,p['WaveBanks'],'<');xb_counts=sample_counts(xw,x['WaveBanks'],'>');bank_counts=sample_counts(ba,b['WaveBanks'],'<')
    pp,ps=census(pf,p['FmodProjects'],'<',pc_counts);xp,xs=census(xf,x['FmodProjects'],'>',xb_counts);_,ms=census(xf,x['FmodProjects'],'>',bank_counts)
    need(ps=={'projects':371,'references':1998,'without_refs':0,'resolved':1998,'unresolved':0} and xs=={'projects':373,'references':2063,'without_refs':1,'resolved':2063,'unresolved':0} and ms['unresolved']==56,'original FEV reference census')
    need(xp.keys()-pp.keys()==set(TARGETS)|{0x3a90deb5} and not xp[0x3a90deb5][2],'new project inventory')
    rows=dict(p['FmodProjects']);result=bytearray(pf[:end]);records=[]
    for key,count in sorted(TARGETS.items()):
        name,z,refs=xp[key];need(len(refs)==count and len(set(refs))==count,'new FEV sample inventory')
        for bank,ordinal in refs:
            need(bank not in p['WaveBanks'] and ordinal<bank_counts[bank],'new FEV bank ordinal')
            old=evidence.record(xw,x['WaveBanks'],bank);new=evidence.record(ba,b['WaveBanks'],bank)
            nz=new.index(b'\0');oz=old.index(b'\0')
            need(new[:nz+1]==old[:oz+1] and new[nz+9:]==old[oz+9:],'new FEV FSB bytes differ')
        raw=evidence.record(xf,x['FmodProjects'],key);native=raw[:z+1]+struct.pack('<I',key)+raw[z+5:]
        need(parse(native,key,'<')==(name,z,refs),'native FEV roundtrip')
        rows[key]=(len(result),len(native),0);names[key]=(name,b'\0'*8);result.extend(native)
        records.append({'id':key,'sample_refs':count,'source_sha256':world.hash256(raw),'native_sha256':world.hash256(native)})
    directory=len(result);result.extend(world.pack_arc_footer(rows,names,directory));struct.pack_into('<I',result,0,directory);world.parse_arc_footer(result,rows)
    need(result[4:end]==pf[4:end] and all(rows[k]==v for k,v in p['FmodProjects'].items()),'original projects changed')
    merged=[(g,rows if g=='FmodProjects' else r) for g,r in groups];index=world.pack_index(merged);need(world.parse_index(index)==merged,'index roundtrip')
    report={'format':'HulkPC-fev-additions-v1','projects':len(rows),'added':len(records),'added_sample_refs':sum(r['sample_refs'] for r in records),'pc_census':ps,'xbox_census':xs,'xbox_against_merged_banks':ms,'deferred_project':0x3a90deb5,'files':{'FMODPROJ.ARC':world.hash256(result),'WAVEBANK.ARC':BANK_ARC,'index.ind':world.hash256(index)},'records':records,'complete_event_vm_verified':False,'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        (data/'FMODPROJ.ARC').write_bytes(result);(data/'WAVEBANK.ARC').write_bytes(ba);(data/'index.ind').write_bytes(index)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('pc-index','pc-fev','pc-wave','xb-index','xb-fev','xb-wave','banks','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.pc_index,a.pc_fev,a.pc_wave,a.xb_index,a.xb_fev,a.xb_wave,a.banks,a.out),indent=2))
