#!/usr/bin/env python3
"""Recover authored pass binding runs, checked against original CTAB names.
PC consumer 0x5a3e05, lookup 0x5a3ce2 in pinned HULK.EXE.
This describes source parameter block slots, not live object addresses.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import zipfile
import zlib

from sm3_effect_pass_catalog import catalog
from sm3_effect_tail_layout import decode_tail
from sm3_source_contract import audit
from sm3_pc_binding_crosswalk import pc_bindings
from build_hulk_pc_bridge import parse_index


def need(ok,reason):
    if not ok:raise ValueError(reason)


def recover(tail,ordinal,stage,bindings,platform):
    need(stage in ('vs','ps') and platform in ('pc','xbox'),'stage/platform')
    groups=tail['parameter_groups'];rows=tail['groups7' if stage=='vs' else 'groups8'];runs=tail['groups9']
    need(len(groups)==3 and [g[0][0] for g in groups]==[0,1,2] and 0<=ordinal<len(rows)//3,'parameter group identity')
    mapped={};source={}
    for group,(start,gid,nf,ns,nb,reserved) in enumerate(rows[ordinal*3:ordinal*3+3]):
        need(gid==group and not reserved and start+nf+ns+nb<=len(runs),'binding run extent')
        desc,hashes,values=groups[group]
        need(desc[2]%16==0 and desc[-1]<=desc[2]//16,'parameter block slot extent')
        names={h[0]:v[0] for h,v in zip(hashes,values)}
        need(len(names)==len(hashes)==len(values)==desc[1],'parameter hash collision')
        for rs,first,count in ((2,start,nf),(3,start+nf,ns),(0,start+nf+ns,nb)):
            for slot,encoded in runs[first:first+count]:
                reg,n=encoded&511,encoded>>9
                key=(rs,reg,n)
                need(n>0 and slot+n<=desc[2]//16 and key not in mapped and (rs,reg) not in source,'duplicate/empty binding run')
                source[rs,reg]=True
                mapped[key]=(group,slot,names)
    out=[];special=[]
    for b in bindings:
        key=(b['register_set'],b['register'],b['registers'])
        if key not in mapped:
            need(b['name']=='RenderPixelOffset' and key==(2,0,1) and
                 (platform,stage) in (('pc','vs'),('xbox','ps')),'unresolved CTAB binding')
            special.append(dict(b,source='separate_render_pixel_offset'))
            continue
        group,slot,names=mapped.pop(key);h=zlib.crc32(b['name'].encode('ascii'))
        need(h in names and names[h]&511==slot,'source name/slot mismatch')
        out.append(dict(b,parameter_group=group,parameter_slot=slot,name_crc32=h,
                        encoded_parameter=names[h],source='effect_parameter_block'))
    need(not mapped,'unowned effect binding run')
    return {'bindings':out,'special':special}


def build(bank,index,arc):
    cat=catalog(bank,index,arc);src=audit(bank)
    records={r['hash']:r for r in json.loads(bank.read('manifest.json'))['records']}
    pcrows=dict(parse_index(index))['ShaderEffects']
    result={};totals={};global_group=None;global_effects=0
    for platform in ('pc','xbox'):
        counts=Counter();passes=[]
        for key,e in cat[platform].items():
            if platform=='pc':
                off,size,_=pcrows[key];raw=arc[off:off+size]
            else:raw=bank.read(records[key]['private_file'])
            tail=decode_tail(raw[e['tail_offset']:],bytes.fromhex(e['header_raw']),'<' if platform=='pc' else '>')
            group=tail['parameter_groups'][0]
            if global_group is None:global_group=group
            need(group==global_group and group[0][1:3]==(42,1328),'global parameter block layout drift')
            global_effects+=1
            need(len(tail['groups7'])==len(tail['groups8'])==3*len(e['techniques']),'per-pass group count')
            for t in e['techniques']:
                stages={}
                for stage in ('vs','ps'):
                    p=t[stage]
                    b=pc_bindings(raw[p['offset']:p['offset']+p['size']],stage.upper()) if platform=='pc' else src['shaders'][p['sha256']]['bindings']
                    r=recover(tail,t['ordinal'],stage,b,platform)
                    stages[stage]=dict(r,source_sha256=p['sha256'])
                    counts['ordinary']+=len(r['bindings']);counts['special']+=len(r['special'])
                    counts['boolean']+=sum(x['register_set']==0 for x in r['bindings'])
                passes.append(dict(effect=key,ordinal=t['ordinal'],group_slots=[g[0][2]//16 for g in tail['parameter_groups']],stages=stages))
        counts['passes']=len(passes);result[platform]=passes;totals[platform]=dict(counts)
    need(totals=={'pc':{'ordinary':419,'special':98,'boolean':0,'passes':98},
                  'xbox':{'ordinary':26700,'special':432,'boolean':6,'passes':2597}},'original binding coverage drift')
    need(global_effects==269,'global parameter block coverage')
    return {'format':'HulkPC-original-material-sources-v1','platforms':result,'totals':totals,
            'shared_global_block':{'effects':global_effects,'parameter_count':42,'bytes':1328,'slots':83},
            'live_parameter_addresses_verified':False,'runtime_verified':False}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('bank','pc-index','pc-archive','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();out=a.out.resolve();root=Path(__file__).resolve().parents[3]
    need(not out.exists() and out!=root and root not in out.parents,'private new output required')
    with zipfile.ZipFile(a.bank) as z:r=build(z,a.pc_index.read_bytes(),a.pc_archive.read_bytes())
    out.parent.mkdir(parents=True,exist_ok=True)
    with out.open('x',encoding='utf-8') as f:json.dump(r,f,indent=2)
    print(json.dumps(r['totals']))


if __name__=='__main__':main()
