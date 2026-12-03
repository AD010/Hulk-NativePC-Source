#!/usr/bin/env python3
"""Resolve all original USA FEV1 sample references against merged PC FSB3 banks.
Write isolated remapped Xbox projects, not an installed FMODPROJ.ARC.
Full authored waveform paths and native truncated FSB names are witnessed;
name equality alone never claims byte or runtime parity.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import struct
import tempfile
from stage_pc_master_wavebanks import parts, world, evidence, PINS, need
from stage_pc_fev_additions import parse, BANK_NAME, XB_FEV

BASE={'index.ind':'58206ee06df2c186fe8baf547e882244ec4bd9b2e0f9b4bfa1a782baa9c42922',
      'WAVEBANK.ARC':'5de36f3ea7bf639b0e2334e9ac94542a1910c210f57c556577e08b4286248beb',
      'FMODPROJ.ARC':'d9edea9962f3a1284b02f76509664fb0e6a503e73644973b435491c9756a8514',
      'SOUNDS.ARC':'2f0938e098c05b3ebce2b91b25b77313e422b85de9bffb3e9b17e7a19302d921'}
TARGETS={0x01501562:24,0x7339bf19:902,0x775fb2c0:5,0xea67ae61:20,0xee927e5c:22}
WAVE=re.compile(rb'\.\./\.\./\.\./raw/audio/[^\0]+\0',re.I)


def references(raw,key,order,banks):
    name,z,refs=parse(raw,key,order)
    matches=list(BANK_NAME.finditer(raw))[4:]
    need(len(matches)==len(refs),'FEV bank reference inventory')
    result=[]
    for m,(bank,ordinal) in zip(matches,refs):
        start=max(0,m.start()-512);prefix=raw[start:m.start()-4];paths=list(WAVE.finditer(prefix))
        need(paths and paths[-1].end()==len(prefix),'missing length-prefixed waveform path')
        path=paths[-1];value=path[0][:-1]
        need(path.start()>=4 and struct.unpack_from('<I',prefix,path.start()-4)[0]==len(value)+1,'waveform path extent')
        short=value.rsplit(b'/',1)[-1][:30]
        need(bank in banks and ordinal<len(banks[bank][5]) and banks[bank][5][ordinal]==short,'source FSB ordinal/name mismatch')
        result.append((bank,ordinal,m.end(),value,short))
    return name,z,result


def remap(raw,key,source,target):
    name,z,refs=references(raw,key,'>',source);native=bytearray(raw);struct.pack_into('<I',native,z+1,key)
    rows=[];changed=[]
    for bank,ordinal,offset,path,short in refs:
        need(bank in target,'target FSB bank missing');names=target[bank][5]
        if ordinal<len(names) and names[ordinal]==short:dest=ordinal
        else:
            hits=[i for i,n in enumerate(names) if n==short]
            need(len(hits)==1,'missing/ambiguous FSB name: '+short.decode('ascii'));dest=hits[0]
        if dest!=ordinal:
            changed.append(offset);struct.pack_into('<I',native,offset,dest)
        same=source[bank][3][ordinal]==target[bank][3][dest] and source[bank][4][ordinal]==target[bank][4][dest]
        rows.append({'bank':bank,'source_ordinal':ordinal,'native_ordinal':dest,'offset':offset,'waveform':path.decode('ascii'),'sample_and_header_byte_equal':same})
    nn,nz,rr=references(native,key,'<',target)
    need((nn,nz)==(name,z) and rr==[(b,row['native_ordinal'],o,p,s) for (b,_,o,p,s),row in zip(refs,rows)],'native FEV reference roundtrip')
    back=bytearray(native);struct.pack_into('>I',back,z+1,key)
    for row in rows:struct.pack_into('<I',back,row['offset'],row['source_ordinal'])
    need(back==raw,'FEV ordinal-only projection changed other fields')
    return bytes(native),rows,len(changed)


def prepare(xb_index,xb_fev,xb_wave,base,out):
    paths=tuple(Path(p).resolve() for p in (xb_index,xb_fev,xb_wave,base,out));xb_index,xb_fev,xb_wave,base,out=paths;root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,*paths[:-1])),'private new output required')
    xi,xf,xw=(p.read_bytes() for p in paths[:3]);need(tuple(map(world.hash256,(xi,xf,xw)))==(PINS['xb_index'],XB_FEV,PINS['xb_arc']),'USA source identity')
    raw={n:(base/'Data'/n).read_bytes() for n in BASE};need({n:world.hash256(v) for n,v in raw.items()}==BASE,'pinned native bank generation')
    g=dict(world.parse_index(raw['index.ind']));x=evidence.groups(xi,'>')
    evidence.checked_arc(xf,x['FmodProjects']);evidence.checked_arc(xw,x['WaveBanks']);world.parse_arc_footer(raw['WAVEBANK.ARC'],g['WaveBanks']);world.parse_arc_footer(raw['FMODPROJ.ARC'],g['FmodProjects'])
    source={k:parts(evidence.record(xw,x['WaveBanks'],k),k,'>') for k in x['WaveBanks']}
    target={k:parts(evidence.record(raw['WAVEBANK.ARC'],g['WaveBanks'],k),k,'<') for k in g['WaveBanks']}
    pc_refs=sum(len(references(evidence.record(raw['FMODPROJ.ARC'],g['FmodProjects'],k),k,'<',target)[2]) for k in g['FmodProjects'])
    need(pc_refs==2039,'native FEV references drift')
    counts=Counter();projects=[];payloads={};changed={}
    for key in sorted(x['FmodProjects']):
        original=evidence.record(xf,x['FmodProjects'],key);native,rows,n=remap(original,key,source,target)
        counts['references']+=len(rows);counts['remapped']+=n;counts['byte_equal']+=sum(r['sample_and_header_byte_equal'] for r in rows)
        if n:
            changed[key]=n
            if key==0x775fb2c0:need(native==evidence.record(raw['FMODPROJ.ARC'],g['FmodProjects'],key),'Scuttle previously merged FEV drift')
            else:payloads[key]=native
        projects.append({'id':key,'references':rows,'remapped':n,'native_sha256':world.hash256(native)})
    need(changed==TARGETS and counts['references']==2063 and counts['remapped']==973 and len(payloads)==4,'source FEV census drift')
    report={'format':'HulkPC-isolated-fev-ordinal-candidates-v1','source_projects':len(projects),'native_existing_references_verified':pc_refs,'counts':dict(counts),'isolated_projects':sorted(payloads),'projects':projects,'project_event_merge_verified':False,'runtime_verified':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';stage.mkdir()
        for key,payload in payloads.items():(stage/f'{key:08x}.pc_candidate').write_bytes(payload)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return {k:v for k,v in report.items() if k!='projects'}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('xb-index','xb-fev','xb-wave','base','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.xb_index,a.xb_fev,a.xb_wave,a.base,a.out),indent=2))
