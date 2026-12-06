#!/usr/bin/env python3
"""Bind six verified new source aliases without discarding prior level patches."""
import argparse,hashlib,json,struct,sys,tempfile,zlib
from collections import Counter
from pathlib import Path
from pc_breakable_model_binding import authenticate_model_binding,bind_dataset_aliases,remap_model_stages
from pc_breakable_dataset_binding import parse_dataset
from pc_breakable_embedded_dependencies import complete_dependencies
from bind_staircase447 import read_qd_bank

def sha(b):return hashlib.sha256(b).hexdigest()
def need(ok,msg):
    if not ok:raise ValueError(msg)
def read(path,pin):
    b=Path(path).read_bytes();need(sha(b)==pin,'input identity '+str(path));return b
PINS={'index.ind':'3f22c435d225483e6e8a90d7db6e55d8131c0e3fbebb646583c917cd626af4bd','MODELS.ARC':'f1f49b35f679dcf34e82b2b0949f7f9d83c7adc916e55bb879df7190203f9850','QUICKDAT.ARC':'f82a63aa8ee403ceb715b9ffc1f95d76f3d09b5290e84c093c64ca6e08c6f6ae','report.json':'d343295cb169c7fc24b79a0bb2cebf3d54d0375bcfba7459d2a65ca830a13947'}
TARGETS={0x97d38aa6,0xbdaaa63c,0xe34e5e49}
def replace_records(r,raw,rows,changes):
    end,names=r.pcfooter(raw,rows);need(r.packfooter(rows,names,end)==raw[end:],'archive footer')
    out=bytearray(raw[:end]);new=dict(rows)
    for k,b in sorted(changes.items()):
        need(k in rows and b and r.rec(raw,rows,k)!=b,'replacement identity')
        new[k]=(len(out),len(b),0);out.extend(b)
    at=len(out);out.extend(r.packfooter(new,names,at));struct.pack_into('<I',out,0,at)
    need(r.pcfooter(out,new)[1]==names and out[4:end]==raw[4:end] and all(new[k]==v for k,v in rows.items() if k not in changes),'archive preservation')
    need(all(r.rec(out,new,k)==b for k,b in changes.items()),'archive readback')
    return bytes(out),new

def build(a):
    helper=Path(a.helper).resolve();read(helper,'d80df9859c6c0feb0dc1cd7ee9cdefe014af2d55ec416713bd76145e34ce5a4f');sys.path.insert(0,str(helper.parent));import reproduce_181 as r
    base,orig,meta=map(Path,(a.base,a.original,a.metadata));idx,ma,qa,report=[read(base/n,pin) for n,pin in PINS.items()];g=r.groups(idx,'<');rep=json.loads(report)
    previous=r.groups(read(a.previous_index,'2ef59bcbf482b23b908ad8f8306486045b16abeac585ba92e5676d6c4ad05565'),'<')
    oldma=read(a.previous_models,'0940e365ebf6defb0c18b1ca8fe13fc304a57f9bf3fcb5d3128dfc824724908c')
    end,_=r.pcfooter(oldma,previous['Models']);need(oldma[4:end]==ma[4:end] and all(g['Models'][k]==v for k,v in previous['Models'].items()) and all(g[gr]==previous[gr] for gr in g if gr!='Models'),'previous generation preservation')
    ds0=read(a.datasets,'f4bc67de604e3ac263be6a66be94a98e890e45268bbef5546340a2662792755f');patch=read(a.patch,'eaf1b9ac61df473b847f00924172ac5384a19f4c15778fd449500f300028451c');oldend=struct.unpack_from('<I',ds0)[0];ds=patch[:4]+ds0[4:oldend]+patch[4:];need(sha(ds)=='a605604b05d25618d120c29615a6ba5511fa26435cddd5064ecc08c5aff5ee89','prior embedded patch')
    ha=read(a.havoks,'f25922c1d3b1128d23e01724c535cbbaeec02035d6ea6464af90bc76cb3cd1f8')
    for b,gr in ((ma,'Models'),(qa,'QuickDatas'),(ha,'Havoks'),(ds,'Datasets')):r.pcfooter(b,g[gr])
    pc=r.groups(read(orig/'indexPC.ind',r.PINS['indexPC.ind']),'<');xb=r.groups(read(orig/'index(3).ind',r.PINS['index(3).ind']),'>');xa=read(orig/'MODELS.ARC',r.PINS['models/MODELS.ARC']);r.xbfooter(xa,xb['Models']);need(authenticate_model_binding(read(orig/'HULK.EXE',r.PINS['HULK.EXE'])),'original model binding')
    mm=json.loads(read(a.model_aliases,'0b58824cf05c9e109e80c211ef1ba25320cb6c0fb70626214da32054373ceb82'))['records'];hm=json.loads(read(a.havok_aliases,'31dffc90d1b3bf15dfe18b77e1a5f1073234f4ed61c0b49d2d43b0d1fd92e485'))['aliases']
    newrows=[dict(t,id=t['model']) for t in rep['records']];oldmap={int(t['id'],16):int(t['alias'],16) for t in mm};maps={int(t['id'],16):int(t['alias'],16) for t in mm+newrows};phys={int(t['source'],16):int(t['alias'],16) for t in hm}
    need(len(oldmap)==122 and len(maps)==len(set(maps.values()))==128 and len(phys)==321 and set(g['Models'])-set(previous['Models'])==set(maps.values())-set(oldmap.values()),'alias census')
    for t in mm+newrows:
        i,j=int(t['id'],16),int(t['alias'],16);x=r.rec(xa,xb['Models'],i);p=r.rec(ma,g['Models'],j);name=f'hulkpc_xbmodel_{i:08x}'.encode();n=p.index(0,6);sname=x[6:x.index(0,6)]
        need(i in pc['Models'] and j not in xb['Models'] and p[6:n]==name and zlib.crc32(name.upper())==j and sha(x)==t['source_sha256'] and sha(p)==t['alias_sha256'] and sha(p[:6]+sname+b'\0'+p[n+1:])==t['native_sha256'],'model alias identity')
    for t in hm:need(sha(r.rec(ha,g['Havoks'],int(t['alias'],16)))==t['alias_sha256'],'Havok alias identity')
    pm=read(meta/'QDMETADA(1).ARC',r.PINS['models/QDMETADA(1).ARC']);xm=read(meta/'QDMETADA.ARC',r.PINS['models/QDMETADA.ARC']);ps={cl:r.schema(r.rec(pm,pc['QDMetadatas'],k),'<',cl) for cl,k in r.META.items()};need(ps=={cl:r.schema(r.rec(xm,xb['QDMetadatas'],k),'>',cl) for cl,k in r.META.items()},'metadata identity')
    xq=read(a.xb_qd,r.PINS['models/QUICKDAT(2).ARC']);r.xbfooter(xq,xb['QuickDatas']);bank=read_qd_bank(read(a.source_bank,'344df7ee357002e7945b417eb0942d11461c6d56896c12bf759f11ebeee19cbf'))
    mixed={gr:{**xb.get(gr,{}),**rows} for gr,rows in g.items()};expected={};required={};replacements={};stats=Counter();missing=set()
    for k,payload in bank.items():
        source=r.rec(xq,xb['QuickDatas'],k);canon,orig_refs,counts=r.qconvert(source,'>','<',xb,ps);_,_,fix,string=r.envelope(canon,'<');prepared=bytearray(canon)
        for off,t in fix.items():
            if string(t)==r.PREFIX+b'Stage':
                pos=72+off+48;v=struct.unpack_from('<I',canon,pos)[0];struct.pack_into('<I',prepared,pos,phys.get(v,v))
        need(bytes(prepared)==payload,'prepared Havok mapping');_,refs,ct=r.qconvert(payload,'<','>',mixed,ps);need(ct==counts and refs=={(gr,phys.get(i,i) if gr=='Havoks' else i) for gr,i in orig_refs},'prepared refs')
        if r.blocked(g,refs):continue
        stats['direct']+=1;shared={i for gr,i in refs if gr=='Models' and i in pc[gr]};absent=shared-maps.keys()
        if absent:stats['blocked_alias']+=1;missing.update(absent);continue
        need(not any(gr in ('Skeletons','HavokMopps','Animations') for gr,i in refs),'unproved structural resource')
        # remap_model_stages requires aliases absent from source namespace;
        # mixed is used solely for prepared Havok refs, so remove new alias IDs.
        source_groups=dict(mixed);source_groups['Models']={i:v for i,v in mixed['Models'].items() if i not in maps.values()}
        new,_=remap_model_stages(payload,maps,source_groups,g,ps,r.qconvert,r.envelope,r.PREFIX)
        _,rr,nc=r.qconvert(new,'<','>',g,ps);need(nc==counts,'bound count');old=r.rec(qa,g['QuickDatas'],k)
        expected[k]=new;required[k]={t for t in rr if t[0] in ('Models','Havoks')}
        if shared-oldmap.keys():need(k in TARGETS and old!=new,'new bound identity');replacements[k]=(old,new)
        else:need(old==new,'previous binding changed');stats['old_bound']+=1
    need(stats=={'direct':447,'blocked_alias':90,'old_bound':354} and set(replacements)==TARGETS and len(expected)==357 and len(missing)==119,'binding census')
    newqa,qrows=replace_records(r,qa,g['QuickDatas'],{k:v[1] for k,v in replacements.items()});ng=dict(g);ng['QuickDatas']=qrows
    resources={(gr,i):r.rec(ma if gr=='Models' else ha,g[gr],i) for gr,i in set().union(*required.values())};changes={};copies=Counter();inserted=Counter();bc=0
    for k in sorted(g['Datasets']):
        raw=r.rec(ds,g['Datasets'],k);before=parse_dataset(raw,g,k);bc+=len(before);existing={(gr,i):raw[p:p+n] for gr,i,_,p,n in before};selected={i for gr,i in existing if gr=='QuickDatas' and i in replacements};deps=set().union(*(required[i] for i in selected)) if selected else set();need(all(existing[t]==resources[t] for t in deps&existing.keys()),'existing dependency mismatch');added={t:resources[t] for t in deps-existing.keys()}
        if selected:
            result,updated,ins=bind_dataset_aliases(raw,k,g,ng,{i:replacements[i] for i in selected},added);need(updated=={i:1 for i in selected} and ins==set(added),'new embedded binding');changes[k]=result;copies.update(updated);inserted.update(gr for gr,i in ins)
        else:result=raw
        complete,extra,matched=complete_dependencies(result,k,ng,expected,required,resources);need(complete==result and not extra,'embedded dependency coverage')
    need(bc==32057 and sum(copies.values())==12 and len(changes)==12,'level census')
    newds,drows=replace_records(r,ds,g['Datasets'],changes);ng['Datasets']=drows;ac=0;verified=Counter()
    for k in sorted(drows):
        raw=r.rec(ds,g['Datasets'],k);result=r.rec(newds,drows,k);before=parse_dataset(raw,g,k);after=parse_dataset(result,ng,k);ac+=len(after);bv={(gr,i):raw[p:p+n] for gr,i,_,p,n in before};av={(gr,i):result[p:p+n] for gr,i,_,p,n in after}
        need([t[:2] for t in after if t[:2] in bv]==[t[:2] for t in before],'relative ordering')
        need(all(av[t]==(replacements[t[1]][1] if t[0]=='QuickDatas' and t[1] in replacements else v) for t,v in bv.items()),'unrelated payload changed')
        for gr,i in av:
            if gr=='QuickDatas' and i in expected:need(av[gr,i]==expected[i] and all(av[t]==resources[t] for t in required[i]),'final embedded proof');verified[i]+=1
    need(ac==bc+sum(inserted.values()) and sum(verified.values())==127,'final level census')
    end=struct.unpack_from('<I',newds)[0];combined=newds[:4]+newds[oldend:];need(combined[:4]+ds0[4:oldend]+combined[4:]==newds,'combined patch');idx2=r.packidx(ng);need(r.groups(idx2,'<')==ng,'index roundtrip')
    files={'index.ind':idx2,'QUICKDAT.ARC':newqa,'DATASETS.shared447_patch.bin':combined};out=Path(a.out);need(not out.exists(),'fresh output')
    report=dict(bound=357,direct=447,missing_shared_aliases=119,new_aliases=6,newly_bound=[f'{k:08x}' for k in sorted(replacements)],embedded_copies=sum(verified.values()),new_embedded_copies=sum(copies.values()),changed_levels=len(changes),inserted=dict(inserted),embedded_records=ac,full_datasets_sha256=sha(newds),patch_base_sha256=sha(ds0),patch_base_old_footer=oldend,files={n:dict(bytes=len(b),sha256=sha(b)) for n,b in files.items()},runtime_verified=False)
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as td:
        p=Path(td)/'candidate';p.mkdir()
        for n,b in files.items():(p/n).write_bytes(b)
        (p/'report.json').write_text(json.dumps(report,indent=2)+'\n');p.rename(out)
    print(json.dumps(report,indent=2))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('helper','base','original','metadata','previous-index','previous-models','datasets','patch','havoks','xb-qd','source-bank','model-aliases','havok-aliases','out'):p.add_argument('--'+k,required=True)
    build(p.parse_args())
