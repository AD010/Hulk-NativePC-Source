#!/usr/bin/env python3
"""Stage the 2117-model, 130-resolved-breakable experimental PC generation.
Uses the already converted Category 7 archives, not the Xbox inputs.
No Windows binaries or installation approval are implied by this operation.
"""
import argparse
import json
import mmap
from pathlib import Path
import shutil
import struct
import tempfile

import stage_category7_resources as previous

PINS = dict(previous.PINS, **{
    'index.ind': 'c11276fbd2adb393b5e4528fe754e454ac6aa274bd204a0cbe9f751a7a59c6e2',
    'MODELS.ARC': '4dd4ce01888e9d33f10de65a89333d2c472aa35760f109ff5f83c04fc563a9f1',
    'QUICKDAT.ARC': 'e494165f8b3ef1d537fab522d96df25209dbcb378969ce2c49d4127cc59ffefb',
})
CHANGED = ('Models', 'QuickDatas')
GROUPS = previous.GROUPS
need = previous.need
MAP = 'HULKBRIDGE-PC-hd-models-v1\nindex.ind\n'+'\n'.join(GROUPS)+'\n'
PROFILE = previous.PROFILE.replace('Category=7\n', 'Category=8\n')

def embedded_records(dataset, groups):
    """Verify embedded model and QuickData copies using bounded PC envelopes."""
    with dataset.open('rb') as f, mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as data:
        for dataset_id,(off,size,z) in groups['Datasets'].items():
            need(not z and size>=14 and data[off:off+9]==bytes(9),'dataset header')
            at,end=off+9,off+size
            def word():
                nonlocal at
                need(at+4<=end,'dataset truncated word')
                v=struct.unpack_from('<I',data,at)[0];at+=4;return v
            def string():
                nonlocal at
                stop=data.find(b'\0',at,min(end,at+512));need(stop>at,'dataset string')
                result=data[at:stop];at=stop+1;return result
            n=word();need(n<=26,'dataset groups');string()
            seen=set()
            lookup={g.lower().encode():g for g in groups}
            for _ in range(n):
                label=string().lower();need(label in lookup and label not in seen,'dataset group identity');seen.add(label)
                group=lookup[label];count=word();need(count<=len(groups[group]),'dataset count');ids=set()
                for _ in range(count):
                    k,length,reserved=word(),word(),word()
                    need(not reserved and k not in ids and k in groups[group] and length==groups[group][k][1] and length>0 and at+length<=end,'dataset resource extent')
                    ids.add(k)
                    if group in CHANGED:
                        yield (dataset_id,group,k),data[at:at+length]
                    at+=length
            need(at==end,'dataset trailing bytes')

def embedded_check(dataset, groups, archives, original):
    counts = dict.fromkeys(CHANGED,0)
    differences={}
    for (dataset_id,group,k),payload in embedded_records(dataset,groups):
        start,length,_=groups[group][k]
        if payload==archives[group][start:start+length]:counts[group]+=1
        else:differences[dataset_id,group,k]=payload
    old_index=original/'indexPC.ind';old_dataset=original/'datasets.arc';old_qd=original/'quickdat(4).arc'
    need(previous.digest(old_index)=='3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a' and
         previous.digest(old_dataset)=='c7bd0931931d9a7fa947607e59727624b00f6aadef5e09c45fe395a171771fd3' and
         previous.digest(old_qd)=='03a6f92ae18dbe27e84f5eccac4304489c42754fd5f44271e1306372a73c65aa','original PC identity')
    old=previous.index(old_index.read_bytes());old_arc=old_qd.read_bytes();witnessed=set()
    for identity,payload in embedded_records(old_dataset,old):
        if identity not in differences:continue
        _,group,k=identity
        need(group=='QuickDatas' and groups[group][k]==old[group][k] and payload==differences[identity], 'new or changed embedded variant')
        start,length,_=old[group][k]
        need(old_arc[start:start+length]==archives[group][start:start+length], 'original QuickData archive variant changed')
        witnessed.add(identity)
    need(witnessed==set(differences) and len(witnessed)==12,'original embedded variant witness census')
    return counts, [{'dataset_id':f'{d:08x}','group':g,'id':f'{k:08x}'} for d,g,k in sorted(witnessed)]

def stage(source, updates, original, output):
    source,updates,original,output=map(lambda p:Path(p).resolve(),(source,updates,original,output))
    need(source.is_dir() and updates.is_dir() and not output.exists() and
         all(output!=p and output not in p.parents and p not in output.parents for p in (source,updates,original)), 'fresh independent staging directory required')
    need(not any(p.name.lower()=='hulk.exe' for p in output.parent.iterdir()) if output.parent.exists() else True,'not a game directory')
    old_path=source/'index.ind';need(previous.digest(old_path)==previous.PINS['index.ind'],'wrong Category 7 base index')
    old=previous.index(old_path.read_bytes());new=previous.index((updates/'index.ind').read_bytes())
    need(list(old)==list(new),'index groups changed')
    need(all(old[g]==new[g] for g in old if g not in CHANGED),'unrelated index changed')
    need(all(all(new[g].get(k)==v for k,v in old[g].items()) for g in CHANGED),'old resource extent changed')
    need(len(new['Models'])==2117 and len(new['Models'])-len(old['Models'])==18 and len(new['QuickDatas'])-len(old['QuickDatas'])==4,'resource census')
    paths={n:[updates/n] if n in ('index.ind','MODELS.ARC','QUICKDAT.ARC') else previous.source_paths(source,n) for n in PINS}
    need(all(p.is_file() for parts in paths.values() for p in parts),'missing component')
    output.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.hulk-stage8-',dir=output.parent) as tmp:
        root=Path(tmp)/'candidate';data=root/'HulkBridge'/'Data';data.mkdir(parents=True)
        for n,pin in PINS.items():
            dest=data/n
            with dest.open('xb') as out:
                for p in paths[n]:
                    with p.open('rb') as f:shutil.copyfileobj(f,out,8<<20)
            need(previous.digest(dest)==pin,'SHA256 mismatch '+n)
        counts={}
        for n,g in GROUPS.items():
            previous.validate_arc(data/n,new[g]);counts[g]=len(new[g])
        owners={g:(data/n).read_bytes() for n,g in GROUPS.items() if g in CHANGED}
        embedded,variants=embedded_check(data/'DATASETS.ARC',new,owners,original)
        (root/'HulkBridge'/'HulkBridge.map').write_bytes(MAP.encode('ascii'))
        (root/'HulkPC_HD_Models_Experimental.ini').write_text(PROFILE,encoding='ascii')
        report={'format':'HulkPC-category8-private-staging-v1','archive_sha256':PINS,'record_counts':counts,
                'embedded_model_quickdata_matches':embedded,'original_embedded_variants_preserved':variants,'direct_breakable_refs_resolved':130,'direct_breakable_refs_total':818,
                'archive_bytes':sum((data/n).stat().st_size for n in PINS),'offline_validated':True,
                'asi_included':False,'runtime_verified':False,'installation_approved':False}
        (root/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
        need(not output.exists(),'output exists');root.rename(output)
    return report

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('source','updates','original','out'):p.add_argument('--'+n,type=Path,required=True)
    a=p.parse_args();print(json.dumps(stage(a.source,a.updates,a.original,a.out),indent=2))
