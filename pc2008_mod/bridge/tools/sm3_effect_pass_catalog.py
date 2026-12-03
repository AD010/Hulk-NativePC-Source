#!/usr/bin/env python3
"""Recover original EoR named techniques and exact VS/PS ownership on both platforms.
Unknown header, state and tail fields are inventoried, NOT declared converted.
Private catalog only; no game payloads in the public repository.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import zipfile
import zlib

from sm3_source_contract import audit
from pc_effect_layout import inspect_effect
from build_hulk_pc_bridge import parse_index, parse_arc_footer, SHA256_PC_INDEX

PC_ARC_SHA='6ff289280581ac91ad4db3e702197afb7e78f38fb1869e3a7adc52d19e692396'


def require(ok,msg):
    if not ok:raise ValueError(msg)


def sha(b):
    return hashlib.sha256(b).hexdigest()


def name_at(b,at):
    end=b.find(b'\0',at,min(at+129,len(b)))
    require(end>at and re.fullmatch(rb'[A-Za-z_][A-Za-z0-9_]*',b[at:end]),'effect name extent')
    return b[at:end].decode('ascii'),end+1


def header(b,key,endian):
    name,at=name_at(b,0)
    require(zlib.crc32(name.upper().encode('ascii'))==key,'effect resource identity')
    require(at+14<=len(b),'effect header extent')
    h=b[at:at+14];at+=14
    count=h[0]
    require(count==h[1]==h[2]==h[5] and h[3]==3,'effect count/schema')
    tech=[]
    for i in range(count):
        label,at=name_at(b,at)
        require(at+13<=len(b),'technique extent')
        crc,field0,field1,a,c,d,field2,field3=struct.unpack_from(endian+'IHH5B',b,at)
        require(crc==zlib.crc32(label.encode('ascii')) and a==c==d==i,
                'technique name or triple index mismatch')
        at+=13
        tech.append({'name':label,'crc32':crc,'ordinal':i,'index_fields':[a,c,d],
                     'unresolved_fields':[field0,field1,field2,field3]})
    return name,h.hex(),tech,at


def xbox_effect(b,key,records):
    name,h,tech,at=header(b,key,'>')
    require(len(records)==2*len(tech),'original program count')
    programs={'VS':[],'PS':[]}
    for i,r in enumerate(records):
        label,at=name_at(b,at)
        require(at+4<=len(b),'program size extent')
        n,=struct.unpack_from('>I',b,at);at+=4
        stage='VS' if i<len(tech) else 'PS'
        require(r['stage']==stage and r['relative_offset']==at and n==r['bytes'] and
                at+n<=len(b) and sha(b[at:at+n])==r['sha256'],'original program ownership')
        programs[stage].append({'name':label,'sha256':r['sha256'],'offset':at,'size':n})
        at+=n
    for i,t in enumerate(tech):
        t['vs']=programs['VS'][i];t['ps']=programs['PS'][i]
    return {'name':name,'header_raw':h,'techniques':tech,'tail_offset':at,
            'tail_sha256':sha(b[at:]),'tail_bytes':len(b)-at}


def pc_effect(b,key):
    name,h,tech,at=header(b,key,'<')
    layout=inspect_effect(b)
    require(layout['name']==name and layout['techniques']==[t['name'] for t in tech],
            'independent PC layout mismatch')
    for p in layout['programs']:
        t=tech[p['ordinal']]
        t[p['stage'].lower()]={'name':p['name'],'sha256':p['sha256'],
            'offset':p['start'],'size':p['end']-p['start'],'version':p['version']}
    require(all('vs'in t and 'ps'in t for t in tech),'PC technique programs incomplete')
    end=layout['tail_offset']
    return {'name':name,'header_raw':h,'techniques':tech,'tail_offset':end,
            'tail_sha256':sha(b[end:]),'tail_bytes':len(b)-end}


def catalog(bank,index,arc):
    require(sha(index)==SHA256_PC_INDEX and sha(arc)==PC_ARC_SHA,'wrong PC source identity')
    src=audit(bank)
    manifest=json.loads(bank.read('manifest.json'))
    groups={}
    for r in manifest['shader_containers']:
        groups.setdefault(r['effect'],[]).append(r)
    xbox={}
    for r in manifest['records']:
        key=r['hash'];b=bank.read(r['private_file'])
        xbox[key]=xbox_effect(b,key,sorted(groups.get(key,[]),key=lambda v:v['relative_offset']))
    actual={(key,t['ordinal'],t['vs']['sha256'],t['ps']['sha256'])
            for key,v in xbox.items() for t in v['techniques']}
    expected={(r['effect'],r['ordinal'],r['vs'],r['ps']) for r in src['pairs']}
    require(actual==expected and len(actual)==2597,'named technique/HEORMAT2 mismatch')
    pc_rows=dict(parse_index(index))['ShaderEffects']
    parse_arc_footer(arc,pc_rows)
    pc={}
    for key,(off,n,reserved) in pc_rows.items():
        require(not reserved and off>=4 and n>0 and off+n<=len(arc),'PC effect extent')
        pc[key]=pc_effect(arc[off:off+n],key)
    duplicates=[]
    for key,v in xbox.items():
        names={}
        for t in v['techniques']:
            names.setdefault(t['name'],[]).append(t['ordinal'])
        duplicates.extend({'effect':key,'name':name,'ordinals':ids} for name,ids in names.items() if len(ids)>1)
    require(len(duplicates)==1 and xbox[duplicates[0]['effect']]['name']=='Rope' and
            duplicates[0]['name']=='Deferred' and duplicates[0]['ordinals']==[0,3], 'unexpected duplicate technique identities')
    shared=[]
    for key in sorted(pc.keys()&xbox.keys()):
        p,x=pc[key],xbox[key]
        require(p['name']==x['name'],'same hash different effect names')
        for t in p['techniques']:
            candidates=[u for u in x['techniques'] if u['name']==t['name'] and u['crc32']==t['crc32']]
            require(len(candidates)<=1,'ambiguous technique')
            if candidates:
                shared.append({'effect':key,'technique':t['name'],'pc_ordinal':t['ordinal'],
                               'xbox_ordinal':candidates[0]['ordinal'],'runtime_verified':False})
    require(len(pc)==36 and len(xbox)==233 and sum(len(v['techniques']) for v in pc.values())==98 and
            len(pc.keys()&xbox.keys())==7 and len(shared)==8,'unexpected original corpus coverage')
    return {'format':'HulkPC-named-effect-catalog-v1','pc':pc,'xbox':xbox,'same_name_techniques':shared,'duplicate_source_technique_names':duplicates,
            'unknown_effect_fields_preserved':True,'material_abi_verified':False,'runtime_verified':False}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('bank','pc-index','pc-archive','out'):p.add_argument('--'+n,type=Path,required=True)
    a=p.parse_args();out=a.out.resolve();repo=Path(__file__).resolve().parents[3]
    require(not out.exists() and out!=repo and repo not in out.parents,'private new output required')
    with zipfile.ZipFile(a.bank) as bank:
        result=catalog(bank,a.pc_index.read_bytes(),a.pc_archive.read_bytes())
    out.parent.mkdir(parents=True,exist_ok=True)
    with out.open('x',encoding='utf-8') as f:json.dump(result,f,indent=2)
    print('233 Xbox effects, 2597 named pairs; 36 PC effects, 98 pairs; 8 exact-name matches; no runtime approval')


if __name__=='__main__':main()
