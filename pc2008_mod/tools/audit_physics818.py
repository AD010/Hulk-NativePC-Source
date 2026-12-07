#!/usr/bin/env python3
"""Offline complete source physics bank; not permission to activate missing models."""
import argparse, hashlib, json, struct, sys
from pathlib import Path
from collections import Counter

def need(ok,msg):
    if not ok: raise ValueError(msg)
def sha(b):return hashlib.sha256(b).hexdigest()
def read(p,pin):
    b=Path(p).read_bytes();need(sha(b)==pin,'SHA256 '+str(p));return b

def build(root,original,rig,out):
    p=root/'physics818';sys.path[:0]=[str(root),str(p),str(p/'codec'),str(p/'variants'),str(rig)]
    for path,pin in {
        root/'reproduce_181.py':'d80df9859c6c0feb0dc1cd7ee9cdefe014af2d55ec416713bd76145e34ce5a4f',
        p/'codec/havok_core.py':'521f09039566428624ac0b589c8249790c3c68eac0abec3653640a08c9479daf',
        p/'codec/physics_reflection.py':'77890730a3414ba0e6624b844690758ab7186bd6396739dc0ca9e2c7c4669a35',
        p/'variants/mopp_core.py':'6241adf91f4d50d8ef520e1f74a5c633be69cf0ce6a708bdf231b0bf8389ddd2',
        p/'variants/pc_mopp_alias.py':'a0e9c84559a36c33b3e00778e247a868a0627814da89c79227676deb6c4cc136',
    }.items():read(path,pin)
    import reproduce_181 as r
    from codec import havok_core as hk
    import mopp_core as mo
    import skeleton_core as sk
    from pc_breakable_havok_binding import rekey as hk_rekey
    from pc_mopp_alias import rekey as mo_rekey
    pc=r.groups(read(original/'indexPC.ind',r.PINS['indexPC.ind']),'<')
    xb=r.groups(read(original/'index(3).ind',r.PINS['index(3).ind']),'>')
    base=r.groups(read(root/'index.ind','8e90c46c522a009bc2731fa86183b106aee5f6eb2dd0934942f2ff4754bf9142'),'<')
    var=r.groups(read(p/'variants/index.ind','79373b10fe5e2f146e61f0935077340bf05e40e313010fb2ea99a24f655097fd'),'<')
    reflection=hk.Reflection(read(original/'HULK.EXE',r.PINS['HULK.EXE']))
    configs={
      'Havoks':(p/'HAVOKS.ARC','3ce309eb6bdc81c05b6133497af0ffeaa62c5ba7a94e3405d4195202cb60a224',p/'HAVOKS(1).ARC','56311212d509fd2b38366f6aa5756e4efeb081015dff898212d04cce3677fca8',root/'HAVOKS.ARC','f25922c1d3b1128d23e01724c535cbbaeec02035d6ea6464af90bc76cb3cd1f8',base,'hulkpc_xbphys_'),
      'HavokMopps':(p/'HAVOKMOP.ARC','d83dfe00cdf38a2518afafc1d7029bfd3085bddf6739ebd17aea2e4a51c2523d',p/'HAVOKMOP(1).ARC','0ea4b1d6f9f97eac0f3f3558d8315460d14a34d2bbed01f04a9bd962f802920a',p/'variants/HAVOKMOP.ARC','d7a9a3b701d448369e4bfdd13c78732f9ba61ee6edb346f42caa402f2a217146',var,'hulkpc_xbmopp_'),
      'Skeletons':(rig/'SKELETON.ARC','4b2c6d1c4989744cce4eff39f63343f982a38718e71b7d2dec9b4e4136e24a02',rig/'SKELETON(1).ARC','f6b95d9e66b65b80a3a5bf3f8bd13d2f28739f832ebd0533ab97a46ef0b373ae',p/'variants/SKELETON.ARC','2a4905e49d640d1b4e6f54e053d19e0b8c32befbe9e0d507f1262a8b298642d2',var,'hulkpc_xbskel_')}
    resource_rows=[];maps={};summary={};union={g:dict(rows) for g,rows in xb.items()}
    for cat,(pp,ph,xp,xh,tp,th,tg,prefix) in configs.items():
        a,b,c=read(pp,ph),read(xp,xh),read(tp,th);pr,xr,tr=pc[cat],xb[cat],tg[cat]
        r.pcfooter(a,pr);r.xbfooter(b,xr);r.pcfooter(c,tr)
        signatures={} if cat=='Havoks' else None
        def convert(raw,k,e,t):
            if cat=='Skeletons':return sk.encode(sk.decode(raw,e,k),t)
            if cat=='Havoks':return hk.convert(raw,k,e,t,reflection,signatures or None)[0]
            return mo.convert(raw,k,e,t,reflection,signatures)[0]
        for k in sorted(pr):
            raw=r.rec(a,pr,k);need(r.rec(c,tr,k)==raw,'PC record changed')
            if cat=='Havoks':
                native,n,_=hk.convert(raw,k,'<','>',reflection)
                for name,sig in n.items():need(signatures.get(name,sig)==sig,'PC signature drift');signatures[name]=sig
                need(hk.convert(native,k,'>','<',reflection,n)[0]==raw,'PC roundtrip')
            elif cat=='HavokMopps':
                native,n,_=mo.convert(raw,k,'<','>',reflection,signatures);signatures=n;need(convert(native,k,'>','<')==raw,'PC MOPP roundtrip')
            else:native=convert(raw,k,'<','>');need(convert(native,k,'>','<')==raw,'PC skeleton roundtrip')
        mapping={};aliases=0
        for k in sorted(xr):
            source=r.rec(b,xr,k);native=convert(source,k,'>','<');need(convert(native,k,'<','>')==source,'source roundtrip')
            if r.rec(c,tr,k)==native:target=k;payload=native
            else:
                need(k in pr,'nonshared physics conflict');name=f'{prefix}{k:08x}'.encode()
                if cat=='Havoks':target,payload=hk_rekey(native,k,name)
                elif cat=='HavokMopps':target,payload=mo_rekey(native,k,name)
                else:target=r.zlib.crc32(name.upper());decoded=sk.decode(native,'<',k);payload=sk.encode((name,*decoded[1:]),'<')
                need(target not in pr and target not in xr,'alias collision');aliases+=1
            need(r.rec(c,tr,target)==payload,'target physics bytes');mapping[k]=target
            group={'Skeletons':0,'HavokMopps':1,'Havoks':2}[cat]
            resource_rows.append((group,k,target,len(source),len(payload),hashlib.sha256(source).digest(),hashlib.sha256(payload).digest()))
        need(len(set(mapping.values()))==len(mapping),'duplicate physical target')
        maps[cat]=mapping;union[cat]=dict(tr)
        summary[cat]={'pc_preserved':len(pr),'source_verified':len(xr),'aliases':aliases,'target_records':len(tr)}
        print(cat,summary[cat],flush=True)
    need(summary=={'Havoks':{'pc_preserved':465,'source_verified':1582,'aliases':321,'target_records':2047},'HavokMopps':{'pc_preserved':360,'source_verified':1018,'aliases':120,'target_records':1378},'Skeletons':{'pc_preserved':100,'source_verified':119,'aliases':71,'target_records':193}},'physics census')
    pm=read(root/'QDMETADA(1).ARC',r.PINS['models/QDMETADA(1).ARC']);xm=read(root/'QDMETADA.ARC',r.PINS['models/QDMETADA.ARC'])
    ps={cl:r.schema(r.rec(pm,pc['QDMetadatas'],k),'<',cl) for cl,k in r.META.items()};need(ps=={cl:r.schema(r.rec(xm,xb['QDMetadatas'],k),'>',cl) for cl,k in r.META.items()},'QD metadata')
    for cl,off,cat in [('Data',44,'Skeletons'),('Data',48,'HavokMopps'),('Stage',48,'Havoks')]:need(r.REFS[cl][off]==cat and any(a==off and t==b'&u32' and not arr for a,f,t,arr in ps[cl]),'field schema')
    src=read(rig/'QUICKDAT(2).ARC',r.PINS['models/QUICKDAT(2).ARC']);r.xbfooter(src,xb['QuickDatas'])
    old=read(root/'source_havok_qds.bin','344df7ee357002e7945b417eb0942d11461c6d56896c12bf759f11ebeee19cbf');need(old[:16]==b'HQDBHV1\0'+struct.pack('<II',1,818),'old bank');at=16;previous={}
    for _ in range(818):
        k,n=struct.unpack_from('<II',old,at);at+=8;need(k not in previous and n<=len(old)-at,'old row');previous[k]=old[at:at+n];at+=n
    need(at==len(old),'old bank extent')
    source_ids=set()
    for k in xb['QuickDatas']:
        _,_,fix,string=r.envelope(r.rec(src,xb['QuickDatas'],k),'>')
        if 0 in fix and string(fix[0])==r.PREFIX+b'Data':source_ids.add(k)
    need(len(xb['QuickDatas'])==3364 and source_ids==set(previous),'complete source census')
    output=bytearray(b'HQDPHY1\0'+struct.pack('<II',1,818));rows=[];counts=Counter();refs_count=Counter();changed=[]
    for k in sorted(previous):
        raw=r.rec(src,xb['QuickDatas'],k);native,refs,ct=r.qconvert(raw,'>','<',xb,ps);need(r.qconvert(native,'<','>',xb,ps)==(raw,refs,ct),'source QD inverse')
        _,_,fx,string=r.envelope(native,'<');v=bytearray(native);hv=bytearray(native);changes=[];stage_rows=[]
        for pos,t in sorted(fx.items()):
            cl=string(t)
            fields=((44,'Skeletons'),(48,'HavokMopps')) if cl==r.PREFIX+b'Data' else ((48,'Havoks'),) if cl==r.PREFIX+b'Stage' else ()
            for off,cat in fields:
                loc=72+pos+off;key=struct.unpack_from('<I',native,loc)[0]
                if not key:continue
                target=maps[cat][key];struct.pack_into('<I',v,loc,target);refs_count[cat]+=1
                if cat=='Havoks':struct.pack_into('<I',hv,loc,target)
                if key!=target:changes.append([loc,cat,f'{key:08x}',f'{target:08x}']);counts[cat+'_remaps']+=1
            if cl==r.PREFIX+b'Stage':
                model,havok=struct.unpack_from('<II',native,72+pos+44);target=maps['Havoks'].get(havok,0);stage_rows.append([pos,f'{model:08x}',f'{havok:08x}',f'{target:08x}']);counts['stages']+=1;counts['stages_with_havok']+=bool(havok)
        need(bytes(hv)==previous[k],'prior Havok-only bank mismatch')
        expect={(gr,maps[gr][i] if gr in maps else i) for gr,i in refs};v=bytes(v);back,rr,cnt=r.qconvert(v,'<','>',union,ps)
        need(rr==expect and cnt==ct and r.qconvert(back,'>','<',union,ps)==(v,rr,cnt),'physical remap inverse')
        undo=bytearray(v)
        for loc,cat,a,b in changes:struct.pack_into('<I',undo,loc,int(a,16))
        need(bytes(undo)==native,'nonphysical field changed');output.extend(struct.pack('<II',k,len(v))+v)
        if v!=previous[k]:changed.append(f'{k:08x}')
        rows.append({'qd':f'{k:08x}','source_sha256':sha(raw),'prepared_sha256':sha(v),'physical_remaps':changes,'stages':stage_rows})
    need(len(rows)==818 and counts=={'stages':1709,'stages_with_havok':1621,'Havoks_remaps':312,'Skeletons_remaps':6} and refs_count=={'Havoks':1621,'Skeletons':13,'HavokMopps':1},'source QD census')
    need(changed==['310d77d0','7cc5d6db','c2d51ebb','e4e4a46e','f9118df6','fa51a475'],'skeleton remap census')
    out.mkdir(parents=True,exist_ok=False);(out/'HQDPHY1.bin').write_bytes(output)
    resource_rows.sort();need(len(resource_rows)==2719,'physics resource catalog count')
    resource_catalog=struct.pack('<8s4I',b'HPHYRES1',1,2719,84,0)+b''.join(struct.pack('<5I32s32s',*row) for row in resource_rows)
    (out/'HPHYRES1.bin').write_bytes(resource_catalog)
    print('HPHYRES1',len(resource_catalog),sha(resource_catalog),flush=True)
    report={'format':'HulkPC-exact-physics-source-bank-v1','physics':summary,'quickdata':len(rows),'counts':dict(counts),'physical_reference_occurrences':dict(refs_count),'changed_from_havok_only':changed,'bank_sha256':sha(output),'bank_bytes':len(output),'rows':rows,'runtime_verified':False,'installation_approved':False}
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps({k:v for k,v in report.items() if k!='rows'},indent=2),flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('root','original','rig','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();build(a.root,a.original,a.rig,a.out)
