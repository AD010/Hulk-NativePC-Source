#!/usr/bin/env python3
"""Rebind one previously dependency-only QD in its global and embedded archives.
Only pinned candidate447, original source QD and proven source-only model/Havok
records qualify. Retain prior indexed and embedded records except the selected QD.
Offline candidate only; no game installation or shader parity claim.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile

PINS = {
    'index.ind':'310873047f90fcc6ba034437ac534266a6c843da0526a74e942886d1693ca0f8',
    'QUICKDAT.ARC':'e399a9e02750ed937a70ce36d915cc243b8980bad3c872fa10e354e5b488029f',
    'MODELS.ARC':'0940e365ebf6defb0c18b1ca8fe13fc304a57f9bf3fcb5d3128dfc824724908c',
    'DATASETS.ARC':'f4bc67de604e3ac263be6a66be94a98e890e45268bbef5546340a2662792755f',
    'HAVOKS.ARC':'f25922c1d3b1128d23e01724c535cbbaeec02035d6ea6464af90bc76cb3cd1f8',
}
QD=0x3a464432
LEVEL=0x7263ccfb
TARGETS={0x7b9e4b0e,0x548ba0f0}
OLD_QD='a7eed5aaa603a97c40707793b21d6b0eb2886b6790be13af5e6411922f32e178'
SOURCE_QD='521f3d1435ec4cd18a92897b18d9e23d2dee05dc469a5b246c8d2d90e972393a'
EXPECTED_DEPS={
    ('Models',0x7b9e4b0e):'97a313a65b2fc84a8d6e58f2308ceb282d227436787b4588d08e16375e7cf815',
    ('Models',0x548ba0f0):'6ec8ad06c927f62fc991a234ff7d0e49c2d849253232aa204169b8c528fa6522',
    ('Havoks',0x7b9e4b0e):'4d8408b18176c8239de42a9d997228785fda69ae75b9e1ca9427bee920956289',
    ('Havoks',0x548ba0f0):'633d9d085afa3e0f448a3d31416b5764dc08485929d5c153aa8374a4b3be8ad1',
}
def need(ok,reason):
    if not ok:raise ValueError(reason)
def sha(data):return hashlib.sha256(data).hexdigest()
def read(path,pin):
    b=Path(path).read_bytes();need(sha(b)==pin,'input SHA: '+str(path));return b

def replace_archive(r,raw,rows,key,old,new):
    end,names=r.pcfooter(raw,rows)
    need(r.packfooter(rows,names,end)==raw[end:] and r.rec(raw,rows,key)==old and old!=new and bool(new),'ARC replacement identity')
    updated=dict(rows);updated[key]=(end,len(new),0)
    patch=struct.pack('<I',end+len(new))+new+r.packfooter(updated,names,end+len(new))
    result=patch[:4]+raw[4:end]+patch[4:]
    need(r.pcfooter(result,updated)[1]==names and result[4:end]==raw[4:end] and r.rec(result,updated,key)==new,'ARC replacement readback')
    need(all(updated[k]==v for k,v in rows.items() if k!=key),'unrelated ARC index changed')
    return result,updated,patch

def read_qd_bank(bank):
    need(bank[:16]==b'HQDBHV1\0'+struct.pack('<II',1,818),'QD bank header')
    at=16;rows={}
    for _ in range(818):
        need(at+8<=len(bank),'QD bank header extent');k,n=struct.unpack_from('<II',bank,at);at+=8
        need(k and k not in rows and 84<=n<=len(bank)-at,'QD bank row extent');rows[k]=bank[at:at+n];at+=n
    need(at==len(bank),'QD bank trailing data');return rows

def build(a):
    helper=Path(a.helper).resolve();read(helper,'d80df9859c6c0feb0dc1cd7ee9cdefe014af2d55ec416713bd76145e34ce5a4f');sys.path.insert(0,str(helper.parent))
    import reproduce_181 as r
    from pc_breakable_dataset_binding import parse_dataset
    from pc_breakable_model_binding import bind_dataset_aliases,authenticate_model_binding
    base,original,meta=map(Path,(a.base,a.original,a.metadata))
    idx,qa,ma=(read(base/n,PINS[n]) for n in ('index.ind','QUICKDAT.ARC','MODELS.ARC'))
    ds=read(a.datasets,PINS['DATASETS.ARC']);ha=read(a.havoks,PINS['HAVOKS.ARC']);g=r.groups(idx,'<')
    for raw,group in ((qa,'QuickDatas'),(ma,'Models'),(ds,'Datasets'),(ha,'Havoks')):r.pcfooter(raw,g[group])
    pc=r.groups(read(original/'indexPC.ind',r.PINS['indexPC.ind']),'<');xb=r.groups(read(original/'index(3).ind',r.PINS['index(3).ind']),'>')
    need(authenticate_model_binding(read(original/'HULK.EXE',r.PINS['HULK.EXE'])),'original model binding code')
    pm=read(meta/'QDMETADA(1).ARC',r.PINS['models/QDMETADA(1).ARC']);xm=read(meta/'QDMETADA.ARC',r.PINS['models/QDMETADA.ARC'])
    ps={cl:r.schema(r.rec(pm,pc['QDMetadatas'],k),'<',cl) for cl,k in r.META.items()}
    need(ps=={cl:r.schema(r.rec(xm,xb['QDMetadatas'],k),'>',cl) for cl,k in r.META.items()},'typed metadata mismatch')
    xq=read(a.xb_qd,r.PINS['models/QUICKDAT(2).ARC']);r.xbfooter(xq,xb['QuickDatas'])
    bank=read_qd_bank(read(a.source_bank,'344df7ee357002e7945b417eb0942d11461c6d56896c12bf759f11ebeee19cbf'))
    old=r.rec(qa,g['QuickDatas'],QD);new=bank[QD];source=r.rec(xq,xb['QuickDatas'],QD)
    need(sha(old)==OLD_QD and sha(new)==SOURCE_QD and len(old)==len(new)==728,'selected QD identity')
    converted,refs,counts=r.qconvert(source,'>','<',xb,ps)
    need(converted==new and r.qconvert(new,'<','>',g,ps)==(source,refs,counts),'exact original QD roundtrip')
    need(refs==set(EXPECTED_DEPS)|{('PclEffects',0x0bd11eca)} and all(i not in pc[gr] for gr,i in EXPECTED_DEPS),'source-only dependencies')
    for (gr,i),pin in EXPECTED_DEPS.items():need(sha(r.rec(ma if gr=='Models' else ha,g[gr],i))==pin,'dependency digest')
    # Check actual fields, not a blind byte-pattern substitution.
    _,_,fix,string=r.envelope(new,'<');stages=sorted(o for o,t in fix.items() if string(t)==r.PREFIX+b'Stage');need(stages==[64,156],'source stages')
    need((20,b'health',b'&float',False) in ps['Stage'] and (56,b'mainSubmodel',b'&u32',False) in ps['Stage'],'field schema')
    need(struct.unpack_from('<f',old,72+64+20)[0]==10 and struct.unpack_from('<f',new,72+64+20)[0]==5,'source health')
    need(all(struct.unpack_from('<I',new,72+o+56)[0]==0 for o in stages),'source submodel field')
    diff={i for i in range(0,len(old),4) if old[i:i+4]!=new[i:i+4]}
    need(diff=={0x9c,0xb4,0xb8,0xc0,0x110,0x114,0x11c},'unexpected changed QD fields')
    newqa,qrows,_=replace_archive(r,qa,g['QuickDatas'],QD,old,new);ng=dict(g);ng['QuickDatas']=qrows
    level=r.rec(ds,g['Datasets'],LEVEL);rows=parse_dataset(level,g,LEVEL);existing={(gr,i):level[p:p+n] for gr,i,_,p,n in rows}
    need(existing.get(('QuickDatas',QD))==old and ('PclEffects',0x0bd11eca) in existing and not (set(EXPECTED_DEPS)&existing.keys()),'original level dependencies')
    additions={(gr,i):r.rec(ma if gr=='Models' else ha,g[gr],i) for gr,i in EXPECTED_DEPS}
    updated,changes,inserted=bind_dataset_aliases(level,LEVEL,g,ng,{QD:(old,new)},additions)
    need(changes=={QD:1} and inserted==set(additions),'embedded binding coverage')
    newds,drows,patch=replace_archive(r,ds,g['Datasets'],LEVEL,level,updated);ng['Datasets']=drows
    # Full readback of each embedded record in all 995 datasets, before and after.
    stats=Counter();selected=0
    for k in sorted(g['Datasets']):
        before=r.rec(ds,g['Datasets'],k);after=r.rec(newds,ng['Datasets'],k)
        br=parse_dataset(before,g,k);ar=parse_dataset(after,ng,k)
        bv={(gr,i):before[p:p+n] for gr,i,_,p,n in br};av={(gr,i):after[p:p+n] for gr,i,_,p,n in ar}
        if k==LEVEL:
            need(set(av)-set(bv)==set(additions) and len(av)==len(bv)+4,'unexpected embedded additions')
            need(all(av[key]==(new if key==('QuickDatas',QD) else v) for key,v in bv.items()),'unrelated embedded record changed')
            need(all(av[key]==v for key,v in additions.items()),'embedded/global dependency mismatch');selected+=1
        else:need(before==after and bv==av and ('QuickDatas',QD) not in bv,'unrelated level changed or additional QD copy')
        stats.update(datasets=1,embedded_before=len(br),embedded_after=len(ar))
    need(stats=={'datasets':995,'embedded_before':31979,'embedded_after':31983} and selected==1,'dataset census')
    # Distinguish direct dependency availability from exact prepared QD bytes.
    mixed={gr:{**xb.get(gr,{}),**rows} for gr,rows in g.items()};census=Counter()
    for k,payload in bank.items():
        rr=r.qconvert(payload,'<','>',mixed,ps)[1]
        if r.blocked(g,rr):continue
        census['direct']+=1
        need(k in g['QuickDatas'],'available QD missing')
        census['exact_before']+=r.rec(qa,g['QuickDatas'],k)==payload
        census['exact_after']+=r.rec(newqa,ng['QuickDatas'],k)==payload
    need(census=={'direct':447,'exact_before':311,'exact_after':312},'QD census')
    newidx=r.packidx(ng);need(r.groups(newidx,'<')==ng and all(ng[gr]==g[gr] for gr in g if gr not in ('QuickDatas','Datasets')),'index readback')
    files={'index.ind':newidx,'QUICKDAT.ARC':newqa,'DATASETS.staircase_patch.bin':patch}
    report=dict(qd=f'{QD:08x}',dataset=f'{LEVEL:08x}',old_qd_sha256=sha(old),new_qd_sha256=sha(new),new_dependencies=[[gr,f'{i:08x}',sha(v)] for (gr,i),v in sorted(additions.items())],counts=dict(stats),qd_counts=dict(census),dataset_patch=dict(base_bytes=len(ds),base_sha256=sha(ds),base_old_footer_offset=struct.unpack_from('<I',ds)[0],result_bytes=len(newds),result_sha256=sha(newds),formula='patch[:4] + base[4:base_old_footer_offset] + patch[4:]'),files={n:dict(bytes=len(b),sha256=sha(b)) for n,b in files.items()},runtime_verified=False,installation_approved=False)
    out=Path(a.out).resolve();need(not out.exists(),'fresh output required');out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as td:
        p=Path(td)/'candidate';p.mkdir()
        for n,b in files.items():(p/n).write_bytes(b)
        (p/'report.json').write_text(json.dumps(report,indent=2)+'\n');p.rename(out)
    print(json.dumps(report,indent=2))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('helper','base','original','metadata','datasets','havoks','xb-qd','source-bank','out'):p.add_argument('--'+k,required=True)
    build(p.parse_args())
