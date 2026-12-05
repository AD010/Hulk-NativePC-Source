#!/usr/bin/env python3
"""Stage witnessed PC-compatible rigid breakable model/QuickData additions.

The original USA material, tangents and texture IDs remain in the source
archive for SM3. Native PC compatibility is not original Xbox shading.
Only append new IDs, retain original PC bytes, never activate/install.
"""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import struct
import tempfile
import zlib
import numpy as np
import audit_pc_world_witnesses as ev
from audit_model_material_layout import PINS, need, sha, surfaces
from model_mesh_groups import read
from model_octvol_codec import convert as footer_convert
from audit_model_vertex_witnesses import lanes, topology
import breakable_codec as qd
from pc_material_texture_route import TextureRoute, make_texture_route
from stage_pc_breakable_archive import xbox_names
from stage_hd_priority_generation import groups, packidx, footer, packfooter

BASE_INDEXES={
    'c11276fbd2adb393b5e4528fe754e454ac6aa274bd204a0cbe9f751a7a59c6e2',
    '3ae54add63c96093ab2c4a1fc2dc55d7782d512e3650ded3e7f0133c780607ce'}
BASE_MODELS='4dd4ce01888e9d33f10de65a89333d2c472aa35760f109ff5f83c04fc563a9f1'
BASE_QD='e494165f8b3ef1d537fab522d96df25209dbcb378969ce2c49d4127cc59ffefb'
XB_QD='0fc4d0354772c0430a410d6d4ca242c5a9cd7dc4a33dcf9dad677ae820f2acbb'
CLASSES={0x4d82b383,0x2d7fc44c,0x5dba1685,0x67c34f4a}


def material(raw,m,order):
    a=m['header_offset'];w=struct.unpack_from(order+'11I',raw,a)
    need(zlib.crc32(raw[a+40:m['end']])==w[9],'material checksum')
    return w,raw[m['block_offset']:m['end']],raw[m['tail_offset']:m['end']]


def family(raw,m):
    w,b,t=material(raw,m,'>')
    # Preserve all eight source words in the output. Word 3 is not part
    # of the material template key; each witness has all eight words equal.
    return w[10],w[:3]+w[4:8],b[:8],len(m['texture_ids']),t


def inventory(g,arc,order):
    return {k:surfaces(ev.record(arc,g['Models'],k),k,order,g['Textures']) for k in g['Models']}


def material_routes(pc,xb,pa,xa,p,x,strict_material_textures=False):
    routes=defaultdict(set)
    for k in sorted(p.keys()&x.keys()):
        pr=ev.record(pa,pc['Models'],k);xr=ev.record(xa,xb['Models'],k)
        for a in x[k][2]:
            aw,_,_=material(xr,a,'>');ids=a['texture_ids']
            if aw[10] not in CLASSES:continue
            for b in p[k][2]:
                bw,_,bt=material(pr,b,'<')
                if a['name'].lower()!=b['name'].lower() or aw[:8]!=bw[:8] or not all(ids.count(t)==1 for t in b['texture_ids']):continue
                if strict_material_textures:
                    try: route=make_texture_route(tuple(ids),tuple(b['texture_ids']),bt)
                    except ValueError: continue
                    routes[family(xr,a)].add((bw[10],route,b''))
                else:
                    routes[family(xr,a)].add((bw[10],tuple(ids.index(t) for t in b['texture_ids']),bt))
    return routes


def fields(m,order):
    decl=bytes.fromhex(m['declaration']);start=0;out={}
    for i in range(0,len(decl),4):
        t,u,j=decl[i:i+3]
        end=decl[i+3] if i+3<len(decl) else m['source_stride']
        if order=='>' and i+4==len(decl):break
        need((u,j) not in out and start<end<=m['source_stride'],'vertex field extent')
        out[u,j]=(t,start,end-start);start=end
    return out


def vertex_recipe(pr,pm,xr,xm):
    p=fields(pm,'<');x=fields(xm,'>');ops=[]
    for (u,j),(t,offset,size) in p.items():
        if (u,j)==(0,0):
            if (t,offset,size)!=(2,0,12):return None
            ops.append(('position',0,0,12));continue
        xf=x.get((u,j))
        if xf is None:
            if t==3 and size==16 and (u,j)==(5,1) and np.all(lanes(pr,pm,'<','f4',4,offset)==1):ops.append(('ones',offset,0,size));continue
            if t==4 and size==4 and (u,j)==(10,0) and np.all(lanes(pr,pm,'<','u1',4,offset)==255):ops.append(('white',offset,0,size));continue
            return None
        xt,xoff,xsize=xf
        if t in (4,5) and size==xsize==4 and xt in (0x10,0x11):
            a=lanes(pr,pm,'<','u1',4,offset);b=lanes(xr,xm,'>','u1',4,xoff)
            same=np.array_equal(a,b);rev=np.array_equal(a,b[:,::-1])
            if same==rev:return None
            ops.append(('reverse' if rev else 'bytes',offset,xoff,size));continue
        if t==3 and size==16 and xt==0x2e and xsize==8:
            a=lanes(pr,pm,'<','f4',4,offset);b=lanes(xr,xm,'>','f2',4,xoff).astype('<f4')
            if not np.isfinite(a).all() or not np.isfinite(b).all():return None
            h=b.astype(np.float16);lo=np.nextafter(h,np.float16(-np.inf)).astype(np.float32);hi=np.nextafter(h,np.float16(np.inf)).astype(np.float32)
            if not np.all((a>=lo)&(a<=hi)):return None
            ops.append(('half',offset,xoff,size));continue
        return None
    return tuple(ops)


def vertex_routes(pc,xb,pa,xa,p,x):
    layouts=defaultdict(set);counts=Counter()
    for k in sorted(p.keys()&x.keys()):
        pr=ev.record(pa,pc['Models'],k);xr=ev.record(xa,xb['Models'],k)
        _,ps,pm=p[k];_,xs,xm=x[k]
        _,pg=read(pr,ps,'<',len(pm));_,xg=read(xr,xs,'>',len(xm));matches=defaultdict(list)
        for g in pg:
            for m in g['meshes']:
                v,i=topology(pr,m,'<');matches[sha(v),sha(i),pm[m['material_index']]['name'].lower()].append(m)
        for g in xg:
            for m in g['meshes']:
                a=xm[m['material_index']];v,i=topology(xr,m,'>');hits=matches[sha(v),sha(i),a['name'].lower()]
                if len(hits)!=1:continue
                b=hits[0];need(topology(pr,b,'<')==(v,i),'topology hash mismatch');counts['topology']+=1
                ops=vertex_recipe(pr,b,xr,m)
                if ops is None:continue
                key=(a['class_crc32'],m['declaration'],pm[b['material_index']]['class_crc32'])
                layouts[key].add((bytes.fromhex(b['declaration']),b['source_stride'],ops));counts['valid']+=1
    need(counts=={'topology':530,'valid':67} and len(layouts)==10,'original vertex witness census')
    return layouts


def vertices(raw,m,stride,ops):
    n=m['vertices'];v=np.empty((n,stride),dtype='u1');seen=set()
    for kind,o,xoff,size in ops:
        need(o+size<=stride and not seen.intersection(range(o,o+size)),'vertex field overlap');seen.update(range(o,o+size))
        if kind=='position':a=lanes(raw,m,'>','u4',3,xoff).astype('<u4').view('u1').reshape(n,12)
        elif kind in ('reverse','bytes'):
            a=lanes(raw,m,'>','u1',4,xoff)
            if kind=='reverse':a=a[:,::-1]
        elif kind=='half':
            a=lanes(raw,m,'>','f2',4,xoff).astype('<f4');need(np.isfinite(a).all(),'extended or nonfinite half');a=a.view('u1').reshape(n,16)
        elif kind=='ones':a=np.ones((n,4),dtype='<f4').view('u1').reshape(n,16)
        elif kind=='white':a=np.full((n,4),255,dtype='u1')
        else:raise ValueError('unknown vertex operation')
        v[:,o:o+size]=a
    need(seen==set(range(stride)),'unowned native vertex bytes')
    return v.tobytes()


def serialize(raw,k,xb,target,routes,layouts):
    name,start,ms=surfaces(raw,k,'>',xb['Textures']);end,gs=read(raw,start,'>',len(ms));z=raw.index(0,6)
    out=bytearray(b'\x01\0\0\0\0\0'+raw[6:z+2]+struct.pack('<I',len(ms)));selected=[];stats=Counter()
    for m in ms:
        w,_,_=material(raw,m,'>');ids=m['texture_ids'];choices=routes.get(family(raw,m),())
        need(w[10] in CLASSES and len(choices)==1 and all(t in target['Textures'] for t in ids),'unwitnessed material or texture')
        c,route,tail=next(iter(choices))
        if isinstance(route,TextureRoute):
            native_ids,tail=route.apply(tuple(ids),lambda t:t in target['Textures'] and target['Textures'][t][1]>0 and not target['Textures'][t][2])
            native_ids=list(native_ids)
        else: native_ids=[ids[j] for j in route]
        selected.append((c,native_ids,tail))
        body=struct.pack('<I',len(native_ids))+struct.pack('<%dI'%len(native_ids),*native_ids)+tail;cb=struct.pack('<I',c)+body
        out.extend(m['name'].encode('ascii')+b'\0'+struct.pack('<10I',*w[:8],len(body),zlib.crc32(cb))+cb)
    out.extend(struct.pack('<fI',1.,len(gs)))
    for g in gs:
        aux=g['aux_words'];out.extend(struct.pack('<i6fIB',g['group_id'],*g['bounds'],0,len(aux)))
        out.extend(struct.pack('<%dI'%len(aux),*aux)+struct.pack('<I',len(g['meshes'])))
        for m in g['meshes']:
            mi=m['material_index'];nv,ni=m['vertices'],m['indices'];key=(ms[mi]['class_crc32'],m['declaration'],selected[mi][0]);choices=layouts.get(key,())
            need(len(choices)==1 and not m['bone_palette'],'unwitnessed rigid vertex declaration')
            decl,stride,ops=next(iter(choices));ordinal=lanes(raw,m,'>','f4',1,m['source_stride']-4)
            need(np.array_equal(ordinal[:,0],np.arange(nv)%16384),'original ordinal lane')
            v=vertices(raw,m,stride,ops);idx=np.frombuffer(raw,dtype='>u2',count=ni,offset=m['index_offset']).astype('<u2')
            out.extend(struct.pack('<I3B',mi,(len(decl)+1)//4,stride,0)+decl+struct.pack('<II',ni,nv)+idx.tobytes()+v+bytes(6))
            stats.update(meshes=1,vertices=nv,indices=ni)
    f,physics=footer_convert(raw[end:],'>','<');need(footer_convert(f,'<','>')==(raw[end:],physics) and not physics.get('octvol_graphs'),'footer roundtrip or unsupported irradiance')
    out.extend(f);result=bytes(out);pn,ps,pm=surfaces(result,k,'<',target['Textures']);pe,pg=read(result,ps,'<',len(pm))
    need(pn==name and len(pm)==len(ms) and len(pg)==len(gs) and result[pe:]==f,'native model reparse')
    for a,b,(c,ids,tail) in zip(ms,pm,selected):
        aw,_,_=material(raw,a,'>');bw,_,bt=material(result,b,'<')
        need(a['name']==b['name'] and aw[:8]==bw[:8] and bw[10]==c and b['texture_ids']==ids and bt==tail,'native material identity')
    for a,b in zip(gs,pg):
        need(all(a[k]==b[k] for k in ('group_id','bounds','aux_words')) and len(a['meshes'])==len(b['meshes']),'native group identity')
        for xm,pm in zip(a['meshes'],b['meshes']):
            mi=xm['material_index'];key=(ms[mi]['class_crc32'],xm['declaration'],selected[mi][0]);decl,stride,ops=next(iter(layouts[key]))
            need(all(xm[k]==pm[k] for k in ('material_index','vertices','indices','bone_palette')) and topology(raw,xm,'>')==topology(result,pm,'<') and pm['declaration']==decl.hex() and result[pm['vertex_offset']:pm['vertex_end']]==vertices(raw,xm,stride,ops),'native mesh readback')
    return result,dict(stats),physics


def append(raw,rows,add):
    end,names=footer(raw,rows);out=bytearray(raw[:end]);new=dict(rows)
    for k,(name,payload) in sorted(add.items()):
        need(k not in new and zlib.crc32(name.upper())==k and payload,'new resource identity')
        new[k]=(len(out),len(payload),0);names[k]=(name,bytes(8));out.extend(payload)
    at=len(out);out.extend(packfooter(new,names,at));struct.pack_into('<I',out,0,at);footer(out,new)
    need(out[4:end]==raw[4:end] and all(new[k]==v for k,v in rows.items()),'base records changed')
    for k,(_,payload) in add.items():need(ev.record(out,new,k)==payload,'appended payload readback')
    return bytes(out),new


def build(pc_index,pc_models,pc_metadata,xb_index,xb_models,xb_metadata,xb_quickdatas,base_index,base_models,base_quickdatas,out,strict_material_textures=False):
    paths=[Path(v).resolve() for v in (pc_index,pc_models,pc_metadata,xb_index,xb_models,xb_metadata,xb_quickdatas,base_index,base_models,base_quickdatas)]
    out=Path(out).resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and root not in out.parents and out!=root and all(out!=p and out not in p.parents and p not in out.parents for p in paths),'fresh private output required')
    pi,pa,md,xi,xa,xmd,xq,bi,ba,bq=[p.read_bytes() for p in paths]
    need((sha(pi),sha(pa),sha(xi),sha(xa))==tuple(PINS[k] for k in ('pc_index','pc_models','xb_index','xb_models')),'original models/index identity')
    need((sha(md),sha(xmd),sha(xq))==(qd.PINS['<'][2],qd.PINS['>'][2],XB_QD),'original metadata/QuickData identity')
    need(sha(bi) in BASE_INDEXES and sha(ba)==BASE_MODELS and sha(bq)==BASE_QD,'base generation identity')
    pc=ev.groups(pi,'<');xb=ev.groups(xi,'>');old=groups(bi);new=dict(old)
    for data,g in ((pa,pc['Models']),(xa,xb['Models']),(md,pc['QDMetadatas']),(xmd,xb['QDMetadatas']),(xq,xb['QuickDatas'])):ev.checked_arc(data,g)
    footer(ba,old['Models']);footer(bq,old['QuickDatas'])
    ps={cl:qd.schema(ev.record(md,pc['QDMetadatas'],k),'<',cl) for cl,k in qd.META.items()};xs={cl:qd.schema(ev.record(xmd,xb['QDMetadatas'],k),'>',cl) for cl,k in qd.META.items()};need(ps==xs,'metadata schema mismatch')
    names=xbox_names(xq,xb['QuickDatas']);records={};missing_models=set()
    for k in sorted(xb['QuickDatas']):
        raw=ev.record(xq,xb['QuickDatas'],k)
        try:h,d,fix,string=qd.envelope(raw,'>')
        except ValueError:continue
        if 0 not in fix or string(fix[0])!=qd.PREFIX+b'Data':continue
        payload,refs,counts=qd.convert(raw,'>','<',xb,ps);need(qd.convert(payload,'<','>',xb,ps)==(raw,refs,counts),'source QuickData roundtrip')
        missing=[(g,i) for g,i in sorted(refs) if i not in old[g]];need(all(g=='Models' for g,i in missing),'unexpected missing dependency group')
        missing_models.update(i for g,i in missing);records[k]=(raw,payload,refs,counts,missing)
    need(len(records)==818 and sum(not v[4] for v in records.values())==130 and len(missing_models)==1258,'base breakable corpus')
    p=inventory(pc,pa,'<');x=inventory(xb,xa,'>');routes=material_routes(pc,xb,pa,xa,p,x,strict_material_textures);layouts=vertex_routes(pc,xb,pa,xa,p,x)
    additions={};audit=[];geometry=Counter();physics=Counter();deferred=Counter()
    for k in sorted(missing_models):
        raw=ev.record(xa,xb['Models'],k)
        try:payload,st,ph=serialize(raw,k,xb,old,routes,layouts)
        except (ValueError,struct.error) as err:deferred[str(err)]+=1;continue
        name=x[k][0].encode('ascii');additions[k]=(name,payload);geometry.update(st);physics.update(ph)
        audit.append(dict(id=f'{k:08x}',name=name.decode('ascii'),source_sha256=sha(raw),native_sha256=sha(payload),meshes=st.get('meshes',0),source_material_keys=[f"{m['material_key']:08x}" for m in x[k][2]]))
    ma,new['Models']=append(ba,old['Models'],additions);qadd={};bc=Counter(total=len(records));resolved=[]
    for k,(raw,payload,refs,counts,missing) in records.items():
        bc['base_resolved']+=not missing
        if any(i not in new[g] for g,i in refs):continue
        need(qd.convert(payload,'<','>',new,ps)==(raw,refs,counts),'target QuickData roundtrip');bc['resolved']+=1
        if k in old['QuickDatas']:bc['shared_identical' if ev.record(bq,old['QuickDatas'],k)==payload else 'shared_preserved']+=1
        else:qadd[k]=(names[k],payload);bc['appended']+=1
        if missing:resolved.append(dict(id=f'{k:08x}',name=names[k].decode('ascii'),missing_before=[[g,f'{i:08x}'] for g,i in missing],appended=k in qadd))
    qar,new['QuickDatas']=append(bq,old['QuickDatas'],qadd);idx=packidx(new)
    need(all(new[g]==old[g] for g in old if g not in ('Models','QuickDatas')) and groups(idx)==new,'unrelated index change')
    if not strict_material_textures: need(len(additions)==104 and len(new['Models'])==2221 and geometry=={'meshes':414,'vertices':32429,'indices':67278} and bc=={'total':818,'base_resolved':130,'resolved':162,'shared_preserved':87,'appended':28,'shared_identical':47},'candidate census drift')
    files={'index.ind':idx,'MODELS.ARC':ma,'QUICKDAT.ARC':qar}
    report=dict(format=('HulkPC-rigid-breakable-texture-route-candidate-v2' if strict_material_textures else 'HulkPC-rigid-breakable-compatibility-candidate-v1'),base_index=sha(bi),files={n:sha(b) for n,b in files.items()},models=len(additions),total_models=len(new['Models']),geometry=dict(geometry),physics=dict(physics),breakables=dict(bc),newly_resolved=resolved,records=audit,source_xbox_materials_preserved_in_original_bank=True,full_xbox_shading_verified=False,game_verified=False,installation_approved=False)
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';stage.mkdir()
        for n,b in files.items():(stage/n).write_bytes(b)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('pc-index','pc-models','pc-metadata','xb-index','xb-models','xb-metadata','xb-quickdatas','base-index','base-models','base-quickdatas','out'):p.add_argument('--'+n,type=Path,required=True)
    p.add_argument('--strict-material-textures',action='store_true',help='Rebind the additional native texture slot; separate unadmitted candidate, not the historical pinned generation.')
    print(json.dumps({k:v for k,v in build(**vars(p.parse_args())).items() if k not in ('records','newly_resolved')},indent=2))
