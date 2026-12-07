#!/usr/bin/env python3
"""Reuse exact source model bodies only; independently convert each target footer.
Offline candidate: original PC models and unrelated archive entries stay intact.
"""
import argparse,hashlib,json,struct,sys
from pathlib import Path
from collections import Counter,defaultdict

def sha(b):return hashlib.sha256(b).hexdigest()
def need(ok,msg):
    if not ok:raise ValueError(msg)
def read(p,h):
    b=Path(p).read_bytes();need(sha(b)==h,'input identity '+str(p));return b
PINS={'index.ind':'4ac43c3aa8d7b6e747bce41af00e2c470f1b3abfc709a30362a61a454c05da9f','QUICKDAT.ARC':'a59e4fa6ced1c4082282631fed68b3bd402da1c3e7b207dba9364caf5b3de602','DATASETS.ARC':'7969b31456ca83c0cdea63a4f6f5f21ae846e4627ccaaee52b3b17ad2b263e9a','MODELS.ARC':'f1f49b35f679dcf34e82b2b0949f7f9d83c7adc916e55bb879df7190203f9850'}
TWINS={0x60cd3ae6:0xf3d1e250,0x96a8171f:0xc9222bc4}

def replace(r,raw,rows,changes):
    end,names=r.pcfooter(raw,rows);need(r.packfooter(rows,names,end)==raw[end:],'ARC footer');out=bytearray(raw[:end]);new=dict(rows)
    for k,b in sorted(changes.items()):
        need(k in rows and r.rec(raw,rows,k)!=b,'replacement');new[k]=(len(out),len(b),0);out.extend(b)
    at=len(out);out.extend(r.packfooter(new,names,at));struct.pack_into('<I',out,0,at)
    need(r.pcfooter(out,new)[1]==names and out[4:end]==raw[4:end] and all(new[k]==v for k,v in rows.items() if k not in changes),'old ARC preservation')
    need(all(r.rec(out,new,k)==b for k,b in changes.items()),'replacement readback');return bytes(out),new

def build(root,original,base,models,out):
    read(root/'reproduce_181.py','d80df9859c6c0feb0dc1cd7ee9cdefe014af2d55ec416713bd76145e34ce5a4f');sys.path[:0]=[str(root),str(root/'dataset447')]
    import reproduce_181 as r
    from pc_breakable_model_binding import rekey_model,authenticate_model_binding,bind_dataset_aliases
    from pc_breakable_dataset_binding import parse_dataset
    need(authenticate_model_binding(read(original/'HULK.EXE',r.PINS['HULK.EXE'])),'original binding code')
    pc=r.groups(read(original/'indexPC.ind',r.PINS['indexPC.ind']),'<');xb=r.groups(read(original/'index(3).ind',r.PINS['index(3).ind']),'>');xa=read(original/'MODELS.ARC',r.PINS['models/MODELS.ARC']);r.xbfooter(xa,xb['Models'])
    g=r.groups(read(base/'index.ind',PINS['index.ind']),'<');qa=read(base/'QUICKDAT.ARC',PINS['QUICKDAT.ARC']);ds=read(base/'DATASETS.ARC',PINS['DATASETS.ARC']);ma=read(models,PINS['MODELS.ARC']);ha=read(root/'HAVOKS.ARC','f25922c1d3b1128d23e01724c535cbbaeec02035d6ea6464af90bc76cb3cd1f8')
    for raw,gr in ((qa,'QuickDatas'),(ma,'Models'),(ha,'Havoks'),(ds,'Datasets')):r.pcfooter(raw,g[gr])
    pm=read(root/'QDMETADA(1).ARC',r.PINS['models/QDMETADA(1).ARC']);xm=read(root/'QDMETADA.ARC',r.PINS['models/QDMETADA.ARC']);ps={c:r.schema(r.rec(pm,pc['QDMetadatas'],k),'<',c) for c,k in r.META.items()};need(ps=={c:r.schema(r.rec(xm,xb['QDMetadatas'],k),'>',c) for c,k in r.META.items()},'typed metadata')
    bank=read(root/'physics818/resourcebank/HQDPHY1.bin','b30831fd4f426553ca4ad49499496d2613dd8ad8076c948bc41f336de4e28fed');oldbank=read(root/'source_havok_qds.bin','344df7ee357002e7945b417eb0942d11461c6d56896c12bf759f11ebeee19cbf');need(bank[:16]==b'HQDPHY1\0'+struct.pack('<II',1,818) and oldbank[:16]==b'HQDBHV1\0'+struct.pack('<II',1,818),'bank header')
    maps={int(t['id'],16):int(t['alias'],16) for t in json.loads(read(root/'dataset447/model_alias_report.json','0b58824cf05c9e109e80c211ef1ba25320cb6c0fb70626214da32054373ceb82'))['records']};maps.update({0x03127409:0xd795c091,0x4ef10e9a:0xca18144a,0x9a1b25b3:0x813f9218,0xb77c22ca:0xb6db07b6,0xbbc4e93b:0x9f41d4ba,0xfc448b61:0xded1c7be});need(len(maps)==len(set(maps.values()))==128,'prior alias census')
    for s,n in maps.items():
        b=r.rec(ma,g['Models'],n);name=f'hulkpc_xbmodel_{s:08x}'.encode();need(s in pc['Models'] and n not in xb['Models'] and b[6:b.index(0,6)]==name and r.zlib.crc32(name.upper())==n,'prior alias identity')
    mixed={gr:{**xb.get(gr,{}),**rows} for gr,rows in g.items()};records={};wanted=set();at=16
    for _ in range(818):
        k,n=struct.unpack_from('<II',bank,at);need(struct.unpack_from('<II',oldbank,at)==(k,n),'bank row');at+=8;payload=bank[at:at+n];legacy=oldbank[at:at+n];at+=n;_,refs,ct=r.qconvert(payload,'<','>',mixed,ps);_,oldrefs,_=r.qconvert(legacy,'<','>',mixed,ps);need({t for t in refs if t[0]!='Skeletons'}=={t for t in oldrefs if t[0]!='Skeletons'},'bank physics delta');records[k]=(payload,refs,ct,legacy);wanted.update(i for gr,i in refs if gr=='Models')
    need(at==len(bank)==len(oldbank) and len(wanted)==1564,'bank extent')
    # Compare the complete source body through the end of the final mesh,
    # not a fuzzy name, texture match, or simplified material signature.
    def decode(raw,idx,k,e):
        b=r.rec(raw,idx['Models'],k);name,kind,pos,ms=r.surfaces(b,k,e,idx['Textures']);end,groups=r.meshes(b,pos,e,ms);return b,name,kind,ms,groups,end
    src={k:decode(xa,xb,k,'>') for k in wanted};known={**{k:k for k in wanted&g['Models'].keys() if k not in pc['Models']},**maps};signatures=defaultdict(list)
    def body(t):return t[0][t[0].index(0,6)+1:t[-1]]
    for k,n in known.items():signatures[sha(body(src[k]))].append((k,n))
    found={}
    for k in sorted(wanted-known.keys()):
        hits=signatures.get(sha(body(src[k])),[])
        if hits:need(len(hits)==1 and body(src[k])==body(src[hits[0][0]]),'exact source twin');found[k]=hits[0][0]
    need(found==TWINS,'exact twin census')
    additions={};proof=[];stats=Counter()
    for k,w in sorted(found.items()):
        x,name,kind,ms,groups,end=src[k];wx,wn,wk,wms,wg,we=src[w];nativeId=known[w];p,pn,pk,pm,pg,pe=decode(ma,g,nativeId,'<');need(kind==wk==pk and ms==wms and len(groups)==len(wg),'source body identity')
        need(pn==wn and len(pm)==len(ms) and len(pg)==len(groups),'native witness owner')
        for s,t in zip(ms,pm):need(s['name']==t['name'] and s['w'][:8]==t['w'][:8],'native surface witness')
        count=Counter()
        for xg,ng in zip(groups,pg):
            need(xg[:3]==ng[:3] and len(xg[3])==len(ng[3]),'native group witness')
            for m,v in zip(xg[3],ng[3]):
                need(m[0]==v[0] and m[3:5]==v[3:5] and m[7]==v[7] and not m[7] and r.topology(x,m,'>')==r.topology(p,v,'<'),'native mesh witness');ops=r.recipe(p,v,x,m)
                if ops is None and ms[m[0]]['class_id'] in (0x4d82b383,0x09c92d4f,0x2d7fc44c) and pm[m[0]]['class_id']==0xbb1a407d and m[1]==bytes.fromhex('0200000c10060010100300142e05001c00050100') and v[1]==bytes.fromhex('0200000c0403001003050020030501') and m[2]==32 and v[2]==48:ops=(('position',0,0,12),('reverse',12,16,4),('half',16,20,16),('ones',32,0,16))
                need(ops is not None and r.vertices(x,m,v[2],ops)==p[v[6]:v[6]+v[2]*v[3]],'exact native vertex conversion');count.update(meshes=1,vertices=m[3],indices=m[4])
        need(r.footerconvert(p[pe:],'<','>')[0]==wx[we:],'witness footer');ft,collision=r.footerconvert(x[end:],'>','<');need(r.footerconvert(ft,'<','>')==(x[end:],collision),'target footer inverse')
        nm=f'hulkpc_xbmodel_{k:08x}'.encode();intermediate=p[:6]+name+b'\0'+p[p.index(0,6)+1:pe]+ft;alias,converted=rekey_model(intermediate,k,nm);need(alias not in g['Models'] and alias not in xb['Models'] and alias not in additions,'alias namespace')
        nn,nkind,at,nms=r.surfaces(converted,alias,'<',g['Textures']);ne,ng=r.meshes(converted,at,'<',nms);need(nn==nm and nkind==kind and nms==pm and len(ng)==len(pg) and converted[ne:]==ft,'native output readback')
        need(converted[6+len(nm)+1:ne]==p[p.index(0,6)+1:pe],'exact witness body readback')
        additions[alias]=(nm,converted);maps[k]=alias;stats.update(count);proof.append(dict(source=f'{k:08x}',witness=f'{w:08x}',alias=f'{alias:08x}',source_sha256=sha(x),witness_sha256=sha(wx),native_sha256=sha(converted),source_footer_equal=x[end:]==wx[we:],collision=collision,geometry=dict(count)))
    newma,mrows=r.append(ma,g['Models'],additions);ng=dict(g);ng['Models']=mrows
    def compose(idx,models,amap):
        expected={};deps={};direct=0
        for k,(payload,refs,ct,legacy) in records.items():
            if r.blocked(idx,refs):continue
            direct+=1
            if any(gr=='Models' and i in pc[gr] and i not in amap for gr,i in refs):continue
            # Six corrected source rigs remain inadmissible until their
            # skinned model owners exist. No silent fallback to old skeletons.
            need(payload==legacy and not any(gr in ('Skeletons','HavokMopps','Animations') for gr,i in refs),'unverified rig binding')
            v=bytearray(payload);_,_,fix,string=r.envelope(payload,'<')
            for off,t in fix.items():
                if string(t)==r.PREFIX+b'Stage':
                    pos=72+off+44;i=struct.unpack_from('<I',v,pos)[0];struct.pack_into('<I',v,pos,amap.get(i,i))
            v=bytes(v);back,rr,cnt=r.qconvert(v,'<','>',idx,ps);need(cnt==ct and rr=={(gr,amap.get(i,i) if gr=='Models' else i) for gr,i in refs} and r.qconvert(back,'>','<',idx,ps)==(v,rr,cnt),'bound QD inverse')
            expected[k]=v;deps[k]={(gr,i):r.rec(models if gr=='Models' else ha,idx[gr],i) for gr,i in rr if gr in ('Models','Havoks')}
        return expected,deps,direct
    before,deps0,direct=compose(g,ma,{s:n for s,n in maps.items() if s not in TWINS});after,deps,direct2=compose(ng,newma,maps)
    need(direct==direct2==447 and len(before)==357 and len(after)==360 and set(after)-set(before)=={0x7233e24e,0xc8b9aad5,0xaea773b6} and all(after[k]==v==r.rec(qa,g['QuickDatas'],k) for k,v in before.items()),'binding census')
    repl={k:(r.rec(qa,g['QuickDatas'],k),after[k]) for k in set(after)-set(before)};newqa,ng['QuickDatas']=replace(r,qa,g['QuickDatas'],{k:v[1] for k,v in repl.items()});changes={};counts=Counter();copies=Counter();before_count=0
    for k in sorted(g['Datasets']):
        raw=r.rec(ds,g['Datasets'],k);rows=parse_dataset(raw,g,k);before_count+=len(rows);existing={(gr,i):raw[p:p+n] for gr,i,_,p,n in rows};selected={i for gr,i in existing if gr=='QuickDatas' and i in repl};required={t:v for i in selected for t,v in deps[i].items()};need(all(existing[t]==v for t,v in required.items() if t in existing),'existing dependency bytes');add={t:v for t,v in required.items() if t not in existing}
        if selected:
            result,updated,inserted=bind_dataset_aliases(raw,k,g,ng,{i:repl[i] for i in selected},add);need(updated=={i:1 for i in selected} and inserted==set(add),'embedded binding');changes[k]=result;counts.update(t[0] for t in inserted);copies.update(updated)
    newds,ng['Datasets']=replace(r,ds,g['Datasets'],changes);after_count=0;verified=Counter()
    for k in sorted(ng['Datasets']):
        old=r.rec(ds,g['Datasets'],k);new=r.rec(newds,ng['Datasets'],k);br=parse_dataset(old,g,k);ar=parse_dataset(new,ng,k);after_count+=len(ar);bv={(gr,i):old[p:p+n] for gr,i,_,p,n in br};av={(gr,i):new[p:p+n] for gr,i,_,p,n in ar}
        need([t[:2] for t in ar if t[:2] in bv]==[t[:2] for t in br] and all(av[t]==(repl[t[1]][1] if t[0]=='QuickDatas' and t[1] in repl else v) for t,v in bv.items()),'embedded preservation')
        for gr,i in av:
            if gr=='QuickDatas' and i in after:need(av[gr,i]==after[i] and all(av[t]==v for t,v in deps[i].items()),'embedded readback');verified[i]+=1
    need(before_count==32113 and after_count==before_count+sum(counts.values()) and sum(verified.values())==127+sum(copies.values()),'final embed census')
    idx=r.packidx(ng);need(r.groups(idx,'<')==ng and all(ng[gr]==g[gr] for gr in g if gr not in ('Models','QuickDatas','Datasets')),'index readback')
    # Delta relative to the latest authenticated DATASETS, not an older release.
    end=struct.unpack_from('<I',ds)[0];patch=newds[:4]+newds[end:];need(patch[:4]+ds[4:end]+patch[4:]==newds,'patch inverse')
    files={'index.ind':idx,'MODELS.ARC':newma,'QUICKDAT.ARC':newqa,'DATASETS.exact_twins_patch.bin':patch};report=dict(direct=447,bound=360,previous_bound=357,aliases=len(maps),models=proof,geometry=dict(stats),newly_bound=[f'{k:08x}' for k in sorted(repl)],embedded_copies=sum(verified.values()),new_copies=sum(copies.values()),changed_levels=len(changes),embedded_records=after_count,inserted=dict(counts),dataset_base_sha256=sha(ds),dataset_base_footer=end,dataset_sha256=sha(newds),files={k:{'bytes':len(b),'sha256':sha(b)} for k,b in files.items()},runtime_verified=False,installation_approved=False)
    out.mkdir(parents=True,exist_ok=False)
    for k,b in files.items():(out/k).write_bytes(b)
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('root','original','base','models','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();build(a.root,a.original,a.base,a.models,a.out)
