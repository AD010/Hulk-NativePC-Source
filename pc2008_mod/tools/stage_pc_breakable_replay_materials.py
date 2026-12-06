#!/usr/bin/env python3
"""Extend the pinned 413 candidate using exact prior legacy material payloads.
Requires the preserved private reproduce_181.py helper (not game extraction).
No claim of Xbox shader equivalence or game validation; never installs files.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile
from collections import Counter, defaultdict

BASE_PINS = {
    'index.ind': '8e90c46c522a009bc2731fa86183b106aee5f6eb2dd0934942f2ff4754bf9142',
    'MODELS.ARC': '0d9b67aee46e59808f3dd3bde1e544f321b1541008ea682ec76df0dcf695757d',
    'QUICKDAT.ARC': '4f9d77d48e4c31dbe467664bad8ef6685d4b9c29b03235d91628cde8b2258906',
}
REPLAY426_PINS = {
    'index.ind': '2b9a5593e71f87528e1c94ad974edfd2c5208716abd5a41b1cf121c783759d6c',
    'MODELS.ARC': '442c040ab85970d6eb876d4877ff1a0bfc153262ee07bcef8ba09d9a597a4508',
    'QUICKDAT.ARC': 'c84a806a19689920db45f8ffd27e52bd76c70dbff1e9a1380e83978f97b27ccd',
}
REPLAY431_PINS = {
    'index.ind': 'fb8ac3a59ce4ae611aaeea00149383cd82f8d1925be33edefd4ac837b3dab6e4',
    'MODELS.ARC': 'ad63d621e3964181e6ecc90659ac43745072fc490536251c2ee97ec851443954',
    'QUICKDAT.ARC': '30ec10ed02c99029a2603ca34acab178acd6be782d954c1454a8dda2eae27d0d',
}
REPLAY433_PINS = {
    'index.ind': '06545f1ffbbde0af2b85d9b2cbf1ff1f7198e5280cf1f787af7010f0c23b9706',
    'MODELS.ARC': 'ad399fc79867a032b600b0d29fdef420ca85bc16bbe215f7d4b79e4639d1abf2',
    'QUICKDAT.ARC': '1b4846e0503d94f10b02b7bcb7e9cb6c0bd8fac7a187202825d0d4b1415ed5d3',
}
SHARED447_PINS = {
    'index.ind': '2ef59bcbf482b23b908ad8f8306486045b16abeac585ba92e5676d6c4ad05565',
    'MODELS.ARC': '0940e365ebf6defb0c18b1ca8fe13fc304a57f9bf3fcb5d3128dfc824724908c',
    'QUICKDAT.ARC': 'f82a63aa8ee403ceb715b9ffc1f95d76f3d09b5290e84c093c64ca6e08c6f6ae',
}
HELPER_SHA = 'd80df9859c6c0feb0dc1cd7ee9cdefe014af2d55ec416713bd76145e34ce5a4f'
BANK_SHA = '344df7ee357002e7945b417eb0942d11461c6d56896c12bf759f11ebeee19cbf'
RIGID, COLLISION, SOURCE_COLLISION = 0xbb1a407d, 0xeeda7df3, 0x5dba1685

def sha(b): return hashlib.sha256(b).hexdigest()
def need(ok, msg):
    if not ok: raise ValueError(msg)
def checked(path, digest):
    b = Path(path).read_bytes(); need(sha(b) == digest, 'input SHA: '+str(path)); return b

def material_key(a, role, separate_surface_word=False):
    # 5b37e3 -> 472f60: fourth surface header word is a separately read
    # float at surface+1c, before class/body loader 5c6b82. Keep its exact
    # bits in output. This key describes legacy payload, not surface state.
    w = a['w']; f = struct.unpack('<f',struct.pack('<I',w[3]))[0]
    need(0 <= f < float('inf'), 'surface float')
    header=w[:3]+w[4:6]+w[7:8] if separate_surface_word else w[:3]+w[4:8]
    return (a['class_id'], header, a['body'][:8], len(a['ids']), a['tail'], role)

def allowed(a, role, v, source, native):
    if v is None: return False
    cls, ids, extra, tail = v
    if extra is not None or len(tail)!=49: return False
    if cls == COLLISION:
        return a['class_id']==SOURCE_COLLISION and not role and not ids and not a['ids']
    if cls != RIGID or not role or len(ids)!=1: return False
    names=source.get(a['class_id'],()); dest=native.get(cls,())
    return len(names)==len(a['ids']) and 0<=ids[0]<len(names) and bool(dest) and names[ids[0]]==dest[0]==0xc73d1ca5

def original_surface_key(a, role, native_class):
    # 5b380d reads source word index 6 into surface+2c; 5c6b82 receives
    # only the stream and reads the material extent/hash/class separately.
    # Require this exact non-float header and active/unused role in retail PC.
    return native_class, bool(role), a['w'][:3]+a['w'][4:8]


def build(a):
    helper=Path(a.helper).resolve();checked(helper,HELPER_SHA);sys.path.insert(0,str(helper.parent))
    import reproduce_181 as r
    from pc_breakable_counted_texture_routes import native_schemas,source_schemas
    src,base=Path(a.original),Path(a.base)
    shared=getattr(a,'shared447',False)
    collision_replay=getattr(a,'collision_replay',False) or shared
    specular=getattr(a,'specular_replay',False)
    extended=getattr(a,'separate_surface_word',False) or specular or collision_replay
    meta=Path(a.metadata_dir) if getattr(a,'metadata_dir',None) else base
    pins=SHARED447_PINS if shared else REPLAY433_PINS if collision_replay else REPLAY431_PINS if specular else REPLAY426_PINS if extended else BASE_PINS
    pcidx=checked(src/'indexPC.ind',r.PINS['indexPC.ind']);xbidx=checked(src/'index(3).ind',r.PINS['index(3).ind'])
    pc,xb=r.groups(pcidx,'<'),r.groups(xbidx,'>')
    pa=checked(src/'MODELS(1).ARC',r.PINS['models/MODELS(1).ARC']);xa=checked(src/'MODELS.ARC',r.PINS['models/MODELS.ARC'])
    bi,ca,cq=[checked(Path(a.models) if shared and n=='MODELS.ARC' else base/n,pins[n]) for n in BASE_PINS];cg=r.groups(bi,'<')
    r.pcfooter(pa,pc['Models']);r.xbfooter(xa,xb['Models']);r.pcfooter(ca,cg['Models']);r.pcfooter(cq,cg['QuickDatas'])
    exe=checked(src/'HULK.EXE',r.PINS['HULK.EXE'])
    for lo,hi,pin in [(0x5b37c5,0x5b3844,'1f57fef875c3d9e3a5d468da16d000fa558ff6413ff238c8507a60bde29deda3'),(0x472f60,0x472f74,'0c5c01e55b81c9dc0c23d5d650a1d69eaaa6e002e2b81285ea0b9c8d7f98154b')]:
        need(sha(exe[lo-0x400e00:hi-0x400e00])==pin,'surface reader')
    if extended:need(sha(exe[0x5c6b82-0x400e00:0x5c6c4c-0x400e00])=='b2b8df254c8393a5ce99971043a8c66cb445ace66aa3c62bfbb9a8cb7b5b9888','original material factory')
    wire=checked(a.wire,'ea924a650020c22097dd3ae6341af7052f6500a53f30245bfea770bac95b36b5')
    source=source_schemas(wire);native=native_schemas(exe,Path(a.pc_effects).read_bytes(),pc['ShaderEffects'])
    wire_rows={};at=16
    while at<len(wire):
        m,i,c,e,k,slots,h0,h1,n,nt=struct.unpack_from('<10I',wire,at);at+=40
        fs=[struct.unpack_from('<9I',wire,at+j*36) for j in range(n)];at+=36*n
        wire_rows[m,i]=(c,k,tuple(f[5] for f in fs if f[1]==1))
    need(len(wire_rows)==11622,'source material census')
    def get(raw,g,k,e):
        b=r.rec(raw,g['Models'],k);name,kind,p,ms=r.surfaces(b,k,e,g['Textures']);end,gs=r.meshes(b,p,e,ms)
        if e=='>':
            for i,s in enumerate(ms):need(wire_rows[k,i]==(s['class_id'],s['w'][9],s['ids']),'original material row')
        return b,name,kind,ms,gs,end
    def roles(ms,gs):return {i:tuple(sorted({(m[1],m[2],bool(m[7])) for g in gs for m in g[3] if m[0]==i})) for i in range(len(ms))}
    original_headers=Counter();retail_routes=defaultdict(set)
    if collision_replay:
        from pc_breakable_collision_replay import select_replay,authenticate_pc_image
        from pc_breakable_counted_texture_routes import select_counted_route
        need(authenticate_pc_image(exe),'inactive collision UV witness')
    spec=None
    if specular:
        from pc_breakable_specular_projection import SpecularProjection,EFFECTS
        from pc_breakable_specular_replay import SpecularReplay
        effects=checked(src/'SHADEREF.ARC','c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd')
        projection=SpecularProjection(exe,r.rec(Path(a.pc_effects).read_bytes(),pc['ShaderEffects'],0x81d1f366),{v[0]:r.rec(effects,xb['ShaderEffects'],v[0]) for v in EFFECTS.values()},wire)
        spec=SpecularReplay(projection,source,native,allowed)
    if extended:
        for k in sorted(pc['Models']):
            _,_,_,ms,gs,_=get(pa,pc,k,'<');rr=roles(ms,gs)
            for i,s in enumerate(ms):original_headers[original_surface_key(s,rr[i],s['class_id'])]+=1
            if (spec is not None or collision_replay) and k in xb['Models']:
                _,_,_,xm,xg,_=get(xa,xb,k,'>');xr=roles(xm,xg)
                for i,s in enumerate(xm):
                    for j,p in enumerate(ms):
                        if spec is not None:spec.observe(k,i,s,p,xr[i],rr[j])
                        if collision_replay and s['name'].lower()==p['name'].lower() and bool(xr[i])==bool(rr[j]):
                            try:key=material_key(s,xr[i],True)
                            except ValueError:continue
                            v=select_counted_route(s,p,source,native) if xr[i] else r.route(s,p)
                            retail_routes[key].add(v if allowed(s,xr[i],v,source,native) else None)
    pmd=checked(meta/'QDMETADA(1).ARC',r.PINS['models/QDMETADA(1).ARC']);xmd=checked(meta/'QDMETADA.ARC',r.PINS['models/QDMETADA.ARC'])
    ps={c:r.schema(r.rec(pmd,pc['QDMetadatas'],k),'<',c) for c,k in r.META.items()};need(ps=={c:r.schema(r.rec(xmd,xb['QDMetadatas'],k),'>',c) for c,k in r.META.items()},'metadata')
    xq=checked(a.xb_qd,r.PINS['models/QUICKDAT(2).ARC']);names=r.xbfooter(xq,xb['QuickDatas'])
    bank=checked(meta/'source_havok_qds.bin',BANK_SHA);need(bank[:16]==b'HQDBHV1\0'+struct.pack('<II',1,818),'QD bank header')
    # Original model IDs and the already audited candidate's Havok aliases.
    mixed={g:{**xb.get(g,{}),**rows} for g,rows in cg.items()};records={};at=16
    for _ in range(818):
        k,n=struct.unpack_from('<II',bank,at);at+=8;payload=bank[at:at+n];at+=n
        converted,refs,counts=r.qconvert(payload,'<','>',mixed,ps)
        orig=r.rec(xq,xb['QuickDatas'],k);original_le,orig_refs,orig_counts=r.qconvert(orig,'>','<',xb,ps)
        # Authenticate that existing Havok remap changed only the permitted stage fields.
        h,d,fix,string=r.envelope(orig,'>');changed=set()
        for pos,tag in fix.items():
            if string(tag)==r.PREFIX+b'Stage':changed.add(72+pos+48)
        need(len(payload)==len(original_le) and counts==orig_counts,'source QD extent')
        check=bytearray(original_le)
        for p in changed:check[p:p+4]=payload[p:p+4]
        need(bytes(check)==payload and r.qconvert(converted,'>','<',mixed,ps)==(payload,refs,counts),'source QD remap')
        need(k not in records,'duplicate QD');records[k]=(payload,refs,counts)
    need(at==len(bank),'QD bank extent')
    pre={k for k,(_,refs,_) in records.items() if not r.blocked(cg,refs)}
    left={m for _,refs,_ in records.values() for g,m in r.blocked(cg,refs)}
    need((len(pre),len(left))==((447,584) if shared else (433,606) if collision_replay else (431,608) if specular else (426,614) if extended else (413,638)) and all(g=='Models' for _,refs,_ in records.values() for g,m in r.blocked(cg,refs)),'base closure')
    prior_aliases={}
    if shared:
        from pc_breakable_model_binding import rekey_model,authenticate_model_binding
        need(authenticate_model_binding(exe),'original model binding')
        alias_records=json.loads(checked(a.model_aliases,'0b58824cf05c9e109e80c211ef1ba25320cb6c0fb70626214da32054373ceb82'))['records']
        prior_aliases={int(t['id'],16):int(t['alias'],16) for t in alias_records}
        need(len(prior_aliases)==len(alias_records)==len(set(prior_aliases.values()))==122,'prior model alias count')
        for t in alias_records:
            i,j=int(t['id'],16),int(t['alias'],16)
            need(sha(r.rec(xa,xb['Models'],i))==t['source_sha256'] and sha(r.rec(ca,cg['Models'],j))==t['alias_sha256'],'prior model alias identity')
        left={m for k in pre for g,m in records[k][1] if g=='Models' and m in pc['Models'] and m not in prior_aliases}
        need(len(left)==125,'missing shared model census')
    obs=defaultdict(set);witness=defaultdict(set);layouts=defaultdict(set);layout_bad=set();layout_count=Counter()
    for k in sorted((cg['Models'].keys()-pc['Models'].keys())&xb['Models'].keys()):
        x,xn,xk,xm,xg,xe=get(xa,xb,k,'>');n,nn,nk,nm,ng,ne=get(ca,cg,k,'<')
        need((xn,xk,len(xm),len(xg))==(nn,nk,len(nm),len(ng)),'prior source-only owner');xr=roles(xm,xg)
        for i,(s,p) in enumerate(zip(xm,nm)):
            need(s['name']==p['name'] and s['w'][:8]==p['w'][:8],'prior surface header')
            try:key=material_key(s,xr[i],extended)
            except ValueError:continue
            v=select_counted_route(s,p,source,native) if collision_replay and xr[i] else r.route(s,p)
            if collision_replay and not allowed(s,xr[i],v,source,native):v=None
            obs[key].add(v);witness[key].add(k)
        for xgroup,ngroup in zip(xg,ng):
            need(xgroup[:3]==ngroup[:3] and len(xgroup[3])==len(ngroup[3]),'prior group')
            for m,v in zip(xgroup[3],ngroup[3]):
                need(m[0]==v[0] and m[7]==v[7] and r.topology(x,m,'>')==r.topology(n,v,'<'),'prior topology')
                key=(xm[m[0]]['class_id'],m[1],nm[m[0]]['class_id'])
                if m[7]:layout_bad.add(key);continue
                ops=r.recipe(n,v,x,m)
                if extended and ops is None and key[0] in (0x4d82b383,0x09c92d4f,0x2d7fc44c) and key[2]==RIGID and m[1]==bytes.fromhex('0200000c10060010100300142e05001c00050100') and v[1]==bytes.fromhex('0200000c0403001003050020030501') and m[2]==32 and v[2]==48:
                    # Existing recipe is already proved; symmetric packed normals
                    # cannot disambiguate byte direction in these isolated rows.
                    ops=(('position',0,0,12),('reverse',12,16,4),('half',16,20,16),('ones',32,0,16))
                if ops is None or r.vertices(x,m,v[2],ops)!=n[v[6]:v[6]+v[2]*v[3]]:layout_bad.add(key);continue
                layouts[key].add((v[1],v[2],ops));layout_count[key]+=1
    additions={};audit=[];rejected=Counter();stats=Counter()
    for k in sorted(left):
        x,name,kind,ms,gs,end=get(xa,xb,k,'>');rr=roles(ms,gs);opts=[];proof=[];modes=[]
        try:
            for i,s in enumerate(ms):
                key=material_key(s,rr[i],extended);values=obs.get(key,set());exact=len(values)==1 and (not extended or len(witness[key])>=2)
                if collision_replay:
                    v=select_replay(s,rr[i],values,witness[key],retail_routes.get(key,set()))
                    need(v is not None,'scoped collision/retail material witness');owners=sorted(witness[key]);mode='inactive-collision' if not rr[i] else 'counted-exact'
                elif spec is not None and (not exact or not allowed(s,rr[i],next(iter(values)),source,native)):
                    candidate=spec.select(k,i,s,rr[i]);need(candidate is not None,'original specular witness');v,owners=candidate;mode='retail-specular'
                else:
                    need(exact,'material witness');v=next(iter(values));owners=sorted(witness[key]);mode='exact'
                need(allowed(s,rr[i],v,source,native),'semantic texture or collision route')
                if extended:need(original_headers[original_surface_key(s,rr[i],v[0])]>0,'retail surface header and role')
                opts.append(v);proof.append(owners);modes.append(mode)
            ft,collision=r.footerconvert(x[end:],'>','<');need(r.footerconvert(ft,'<','>')==(x[end:],collision),'footer roundtrip')
            out=bytearray(b'\x01\0\0\0\0\0'+name+b'\0'+bytes([kind])+struct.pack('<I',len(ms)));selected=[]
            for s,(cls,ids,extra,tail) in zip(ms,opts):
                tex=tuple(s['ids'][i] for i in ids);need(all(t in cg['Textures'] for t in tex),'target texture')
                body=struct.pack('<II',cls,len(tex))+struct.pack('<%dI'%len(tex),*tex)+bytes(4)+tail
                out.extend(s['name']+b'\0'+struct.pack('<10I',*s['w'][:8],len(body)-4,r.zlib.crc32(body))+body);selected.append((cls,tex,bytes(4)+tail))
            out.extend(struct.pack('<fI',1.,len(gs)));vertices=[];counts=Counter()
            for gid,bounds,aux,mm in gs:
                out.extend(struct.pack('<i6fIB',gid,*bounds,0,len(aux))+struct.pack('<%dI'%len(aux),*aux)+struct.pack('<I',len(mm)))
                for m in mm:
                    mi,decl,stride,nv,ni,ib,vb,pal=m;key=(ms[mi]['class_id'],decl,opts[mi][0]);choices=layouts.get(key,set())
                    need(not pal and len(choices)==1 and key not in layout_bad and layout_count[key]>=2,'vertex route')
                    nd,ns,ops=next(iter(choices));need(r.np.array_equal(r.lanes(x,m,'>','f4',1,stride-4)[:,0],r.np.arange(nv)%16384),'ordinal lane')
                    v=r.vertices(x,m,ns,ops);idx=r.np.frombuffer(x,dtype='>u2',count=ni,offset=ib).astype('<u2')
                    out.extend(struct.pack('<I3B',mi,(len(nd)+1)//4,ns,0)+nd+struct.pack('<II',ni,nv)+idx.tobytes()+v+bytes(6));vertices.append(v);counts.update(meshes=1,vertices=nv,indices=ni)
            out.extend(ft);payload=bytes(out);nn,nk,at,nm=r.surfaces(payload,k,'<',cg['Textures']);ne,ng=r.meshes(payload,at,'<',nm)
            need((nn,nk,len(nm),len(ng))==(name,kind,len(ms),len(gs)) and payload[ne:]==ft,'native readback')
            for s,p,v in zip(ms,nm,selected):need(s['name']==p['name'] and s['w'][:8]==p['w'][:8] and (p['class_id'],p['ids'],p['tail'])==v,'native material readback')
            i=0
            for xgroup,ngroup in zip(gs,ng):
                need(xgroup[:3]==ngroup[:3] and len(xgroup[3])==len(ngroup[3]),'native group readback')
                for m,v in zip(xgroup[3],ngroup[3]):
                    need(m[0]==v[0] and m[7]==v[7] and r.topology(x,m,'>')==r.topology(payload,v,'<') and payload[v[6]:v[6]+v[2]*v[3]]==vertices[i],'native mesh readback');i+=1
        except (ValueError,struct.error) as err:rejected[str(err)]+=1;continue
        if shared:
            alias_name=f'hulkpc_xbmodel_{k:08x}'.encode()
            alias,alias_payload=rekey_model(payload,k,alias_name)
            need(alias not in cg['Models'] and alias not in xb['Models'] and alias not in additions,'alias namespace')
            restored=alias_payload[:6]+name+b'\0'+alias_payload[alias_payload.index(0,6)+1:]
            need(restored==payload,'alias inverse identity')
            additions[alias]=(alias_name,alias_payload)
        else:additions[k]=(name,payload)
        stats.update(counts);audit.append(dict(model=f'{k:08x}',name=name.decode(),source_sha256=sha(x),native_sha256=sha(payload),witnesses=proof,geometry=dict(counts)))
        if shared:audit[-1].update(alias=f'{alias:08x}',alias_sha256=sha(alias_payload))
        if specular or collision_replay:audit[-1]['material_modes']=modes
    ma,new_models=r.append(ca,cg['Models'],additions);ng=dict(cg);ng['Models']=new_models
    post={k for k,(_,refs,_) in records.items() if not r.blocked(ng,refs)};newly=post-pre
    qadd={k:(names[k],records[k][0]) for k in sorted(newly) if k not in cg['QuickDatas']};qa,ng['QuickDatas']=r.append(cq,cg['QuickDatas'],qadd);ind=r.packidx(ng)
    exact=0;unshared=0;newq=[]
    for k in sorted(post):
        payload,refs,counts=records[k];n=r.rec(qa,ng['QuickDatas'],k);x,rr,ct=r.qconvert(n,'<','>',ng,ps);need(r.qconvert(x,'>','<',ng,ps)==(n,rr,ct),'native QD roundtrip')
        if k not in newly:continue
        same=payload==n;shared=sorted(m for g,m in refs if g=='Models' and m in pc['Models']);exact+=same;unshared+=same and not shared
        newq.append(dict(qd=f'{k:08x}',source_payload_equal=same,shared_models=[f'{m:08x}' for m in shared]))
    need(all(ng[g]==cg[g] for g in cg if g not in ('Models','QuickDatas')),'unrelated index change')
    missing={m for _,refs,_ in records.values() for g,m in r.blocked(ng,refs)}
    files={'MODELS.ARC':ma,'QUICKDAT.ARC':qa,'index.ind':ind};report=dict(format='HulkPC-inactive-collision-replay-v1' if collision_replay else 'HulkPC-retail-specular-replay-v1' if specular else 'HulkPC-separate-surface-word-replay-v1' if extended else 'HulkPC-legacy-material-replay-candidate-v1',base_closure=len(pre),source_direct_closure=len(post),remaining_records=818-len(post),remaining_models=len(missing),new_models=len(additions),new_qd=len(qadd),new_exact_payload=exact,new_exact_no_shared_model=unshared,newly_closed=newq,geometry=dict(stats),rejected=dict(rejected),records=audit,files={n:dict(bytes=len(v),sha256=sha(v)) for n,v in files.items()},runtime_verified=False,installation_approved=False)
    if shared:
        maps={**prior_aliases,**{int(t['model'],16):int(t['alias'],16) for t in audit}}
        def missing_shared(k,aliases):return {m for g,m in records[k][1] if g=='Models' and m in pc['Models'] and m not in aliases}
        before={k for k in pre if not missing_shared(k,prior_aliases)}
        after={k for k in post if not missing_shared(k,maps)}
        need(len(before)==354 and post==pre and qa==cq,'shared mode base binding')
        report.update(format='HulkPC-shared447-alias-candidate-v1',prior_bindable=len(before),new_bindable=len(after),newly_bindable_qds=[f'{k:08x}' for k in sorted(after-before)],remaining_shared_aliases=len(set().union(*(missing_shared(k,maps) for k in post))))
    output=Path(a.out).resolve();need(not output.exists() and output!=base.resolve() and output!=src.resolve(),'fresh output');output.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as td:
        p=Path(td)/'candidate';p.mkdir()
        for n,b in files.items():(p/n).write_bytes(b)
        (p/'report.json').write_text(json.dumps(report,indent=2)+'\n');p.rename(output)
    print(json.dumps({k:v for k,v in report.items() if k!='records'},indent=2));return report

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('helper','original','base','wire','pc-effects','xb-qd','out'):p.add_argument('--'+n,required=True)
    p.add_argument('--metadata-dir')
    p.add_argument('--separate-surface-word',action='store_true')
    p.add_argument('--specular-replay',action='store_true')
    p.add_argument('--collision-replay',action='store_true')
    p.add_argument('--shared447',action='store_true')
    p.add_argument('--models')
    p.add_argument('--model-aliases')
    build(p.parse_args())
