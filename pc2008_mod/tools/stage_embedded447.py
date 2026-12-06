#!/usr/bin/env python3
"""Complete Model/Havok embedding for the exact prepared 447 candidate.
Requires the separately verified staircase binding. Output a combined patch
relative to the previous pinned DATASETS generation, not a game installation.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import struct
import sys
import tempfile
import zlib
from bind_staircase447 import read,sha,need,read_qd_bank,PINS
from pc_breakable_embedded_dependencies import complete_dependencies
from pc_breakable_dataset_binding import parse_dataset

STAGE_PINS={
    'index.ind':'df8dd7357fdb40a18f743c5fb892c698b99ad6c65876880812722f7bda04a003',
    'QUICKDAT.ARC':'f82a63aa8ee403ceb715b9ffc1f95d76f3d09b5290e84c093c64ca6e08c6f6ae',
    'DATASETS.staircase_patch.bin':'c6089d47cfc276b79560f5a616639d506eaf79c267e910848dfd3cb5f1eb0326',
}
STRUCTURAL={'Models','Havoks','Skeletons','HavokMopps','Animations'}

def build(a):
    helper=Path(a.helper).resolve();read(helper,'d80df9859c6c0feb0dc1cd7ee9cdefe014af2d55ec416713bd76145e34ce5a4f');sys.path.insert(0,str(helper.parent))
    import reproduce_181 as r
    stage,original,meta=map(Path,(a.stage,a.original,a.metadata))
    idx,qa,patch=(read(stage/n,STAGE_PINS[n]) for n in STAGE_PINS);g=r.groups(idx,'<')
    ma=read(a.models,PINS['MODELS.ARC']);ha=read(a.havoks,PINS['HAVOKS.ARC']);base=read(a.datasets,PINS['DATASETS.ARC'])
    old_end=struct.unpack_from('<I',base)[0];need(4<=old_end<len(base),'base footer')
    ds=patch[:4]+base[4:old_end]+patch[4:];need(sha(ds)=='3583a4cf5726fe419e9114311ea4f0b1720a171093ef9c5f2975b35a9d75da85','staircase patch reconstruction')
    for raw,group in ((qa,'QuickDatas'),(ma,'Models'),(ha,'Havoks'),(ds,'Datasets')):r.pcfooter(raw,g[group])
    pc=r.groups(read(original/'indexPC.ind',r.PINS['indexPC.ind']),'<');xb=r.groups(read(original/'index(3).ind',r.PINS['index(3).ind']),'>')
    xa=read(original/'MODELS.ARC',r.PINS['models/MODELS.ARC']);r.xbfooter(xa,xb['Models'])
    pm=read(meta/'QDMETADA(1).ARC',r.PINS['models/QDMETADA(1).ARC']);xm=read(meta/'QDMETADA.ARC',r.PINS['models/QDMETADA.ARC'])
    ps={cl:r.schema(r.rec(pm,pc['QDMetadatas'],k),'<',cl) for cl,k in r.META.items()}
    need(ps=={cl:r.schema(r.rec(xm,xb['QDMetadatas'],k),'>',cl) for cl,k in r.META.items()},'typed metadata mismatch')
    xq=read(a.xb_qd,r.PINS['models/QUICKDAT(2).ARC']);r.xbfooter(xq,xb['QuickDatas'])
    bank=read_qd_bank(read(a.source_bank,'344df7ee357002e7945b417eb0942d11461c6d56896c12bf759f11ebeee19cbf'))
    mm=json.loads(read(a.model_aliases,'0b58824cf05c9e109e80c211ef1ba25320cb6c0fb70626214da32054373ceb82'))['records']
    hm=json.loads(read(a.havok_aliases,'31dffc90d1b3bf15dfe18b77e1a5f1073234f4ed61c0b49d2d43b0d1fd92e485'))['aliases']
    maps={int(t['id'],16):int(t['alias'],16) for t in mm};phys={int(t['source'],16):int(t['alias'],16) for t in hm}
    need(len(mm)==len(maps)==len(set(maps.values()))==122 and len(hm)==len(phys)==len(set(phys.values()))==321,'alias census')
    for t in mm:
        i,j=int(t['id'],16),int(t['alias'],16);source=r.rec(xa,xb['Models'],i);target=r.rec(ma,g['Models'],j)
        name=f'hulkpc_xbmodel_{i:08x}'.encode();end=target.index(0,6);sname=source[6:source.index(0,6)]
        need(target[6:end]==name and zlib.crc32(name.upper())==j and sha(source)==t['source_sha256'] and sha(target)==t['alias_sha256'] and sha(target[:6]+sname+b'\0'+target[end+1:])==t['native_sha256'],'model alias identity')
    for t in hm:
        i,j=int(t['source'],16),int(t['alias'],16);need(sha(r.rec(ha,g['Havoks'],j))==t['alias_sha256'],'Havok alias identity')
    mixed={gr:{**xb.get(gr,{}),**rows} for gr,rows in g.items()};expected={};required={};census=Counter();missing_aliases=Counter()
    for k,payload in bank.items():
        source=r.rec(xq,xb['QuickDatas'],k);canon,orig_refs,counts=r.qconvert(source,'>','<',xb,ps)
        _,_,fix,string=r.envelope(canon,'<');stages=sorted(o for o,t in fix.items() if string(t)==r.PREFIX+b'Stage')
        prepared=bytearray(canon)
        for o in stages:
            pos=72+o+48;hv=struct.unpack_from('<I',canon,pos)[0];struct.pack_into('<I',prepared,pos,phys.get(hv,hv))
        need(bytes(prepared)==payload,'prepared source Havok remap')
        conv,refs,ct=r.qconvert(payload,'<','>',mixed,ps);need(ct==counts and refs=={(gr,phys.get(i,i) if gr=='Havoks' else i) for gr,i in orig_refs},'prepared reference graph')
        census['source']+=1
        if r.blocked(g,refs):continue
        census['direct']+=1;shared={i for gr,i in refs if gr=='Models' and i in pc[gr]}
        absent=shared-maps.keys()
        if absent:census['missing_shared_model_alias']+=1;missing_aliases.update(absent);continue
        need(not any(gr in ('Skeletons','HavokMopps','Animations') and i in pc[gr] for gr,i in refs),'unverified shared structural dependency')
        new=bytearray(payload)
        for o in stages:
            pos=72+o+44;m=struct.unpack_from('<I',payload,pos)[0];struct.pack_into('<I',new,pos,maps.get(m,m))
        new=bytes(new);converted,rr,nc=r.qconvert(new,'<','>',g,ps)
        need(nc==counts and rr=={(gr,maps.get(i,i) if gr=='Models' else i) for gr,i in refs} and r.qconvert(converted,'>','<',g,ps)==(new,rr,nc),'bound reference graph')
        need(r.rec(qa,g['QuickDatas'],k)==new,'global QD binding');expected[k]=new;required[k]={t for t in rr if t[0] in STRUCTURAL}
        need(all(gr in ('Models','Havoks') for gr,i in required[k]),'unsupported structural dependency');census['bound']+=1
    need(census=={'source':818,'direct':447,'missing_shared_model_alias':93,'bound':354} and len(missing_aliases)==125,'source binding census')
    resources={(gr,i):r.rec(ma if gr=='Models' else ha,g[gr],i) for gr,i in set().union(*required.values())}
    changes={};inserted=Counter();copies=Counter();incomplete=0;proof=[];before_count=0
    for k in sorted(g['Datasets']):
        raw=r.rec(ds,g['Datasets'],k);rows=parse_dataset(raw,g,k);before_count+=len(rows)
        present={(gr,i) for gr,i,*_ in rows};selected={i for gr,i in present if gr=='QuickDatas' and i in expected}
        incomplete+=sum(not required[i]<=present for i in selected)
        result,added,matched=complete_dependencies(raw,k,g,expected,required,resources);need(matched==selected,'embedded selection')
        copies.update(matched)
        if not added:need(result==raw,'unneeded mutation');continue
        changes[k]=result;inserted.update(gr for gr,i in added)
        proof.append(dict(dataset=f'{k:08x}',old_sha256=sha(raw),new_sha256=sha(result),added=[[gr,f'{i:08x}'] for gr,i in sorted(added)]))
    need(before_count==31983 and len(changes)==17 and incomplete==28 and sum(copies.values())==115 and len(copies)==64 and inserted=={'Models':37,'Havoks':37},'embedded candidate census')
    end,names=r.pcfooter(ds,g['Datasets']);need(r.packfooter(g['Datasets'],names,end)==ds[end:],'dataset footer roundtrip');drows=dict(g['Datasets']);tail=bytearray(ds[old_end:end]);at=end
    for k,b in sorted(changes.items()):drows[k]=(at,len(b),0);tail.extend(b);at+=len(b)
    combined=struct.pack('<I',at)+tail+r.packfooter(drows,names,at);newds=combined[:4]+base[4:old_end]+combined[4:]
    ng=dict(g);ng['Datasets']=drows;need(r.pcfooter(newds,drows)[1]==names and newds[4:end]==ds[4:end],'old indexed archive bytes changed')
    after_count=0;verified=Counter()
    for k in sorted(g['Datasets']):
        raw=r.rec(ds,g['Datasets'],k);result=r.rec(newds,drows,k);before=parse_dataset(raw,g,k);after=parse_dataset(result,ng,k)
        bv={(gr,i):raw[p:p+n] for gr,i,_,p,n in before};av={(gr,i):result[p:p+n] for gr,i,_,p,n in after};after_count+=len(after)
        need(all(av[key]==v for key,v in bv.items()),'unrelated embedded payload changed')
        selected={i for gr,i in bv if gr=='QuickDatas' and i in expected};deps=set().union(*(required[i] for i in selected)) if selected else set()
        need(set(av)-set(bv)==deps-bv.keys() and all(av[t]==resources[t] for t in deps),'embedded dependency readback')
        for i in selected:need(av['QuickDatas',i]==expected[i],'embedded QD readback');verified[i]+=1
        if k not in changes:need(raw==result and g['Datasets'][k]==drows[k],'unrelated indexed level changed')
        need(complete_dependencies(result,k,ng,expected,required,resources)==(result,set(),selected),'embedded second-pass idempotence')
    need(after_count==32057 and verified==copies,'complete embedded census')
    newidx=r.packidx(ng);need(r.groups(newidx,'<')==ng and all(ng[gr]==g[gr] for gr in g if gr!='Datasets'),'index readback')
    files={'index.ind':newidx,'QUICKDAT.ARC':qa,'DATASETS.complete447_patch.bin':bytes(combined)}
    report=dict(qd_counts=dict(census),unique_missing_model_aliases=len(missing_aliases),missing_model_aliases={f'{k:08x}':v for k,v in sorted(missing_aliases.items())},datasets=995,embedded_records_before=31983,embedded_records_after=after_count,additional_levels=len(changes),embedded_qd_copies=sum(copies.values()),distinct_embedded_qds=len(copies),incomplete_copies_before=incomplete,incomplete_copies_after=0,inserted=dict(inserted),changed_levels=proof,dataset_patch=dict(base_bytes=len(base),base_sha256=sha(base),base_old_footer_offset=old_end,result_bytes=len(newds),result_sha256=sha(newds),formula='patch[:4] + base[4:base_old_footer_offset] + patch[4:]'),files={n:dict(bytes=len(b),sha256=sha(b)) for n,b in files.items()},runtime_verified=False,installation_approved=False)
    out=Path(a.out).resolve();need(not out.exists(),'fresh output required');out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as td:
        p=Path(td)/'candidate';p.mkdir()
        for n,b in files.items():(p/n).write_bytes(b)
        (p/'report.json').write_text(json.dumps(report,indent=2)+'\n');p.rename(out)
    print(json.dumps({k:v for k,v in report.items() if k not in ('missing_model_aliases','changed_levels')},indent=2))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('helper','stage','original','metadata','datasets','models','havoks','xb-qd','source-bank','model-aliases','havok-aliases','out'):p.add_argument('--'+k,required=True)
    build(p.parse_args())
