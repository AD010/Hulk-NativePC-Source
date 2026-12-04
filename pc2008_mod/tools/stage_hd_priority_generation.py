#!/usr/bin/env python3
"""Build a private HD-priority PC generation from authenticated prior archives.
Preserves PC UI and rejects non-witnessed material/format/aspect changes.
Writes one payload per texture ID and rewrites every embedded PC texture
occurrence for selected IDs. Offline only; no game files are overwritten.
"""
import argparse, hashlib, json, mmap, struct, tempfile
from pathlib import Path

BASE_INDEX = "0963c29d150a818d3dde34967e445791ad2bfa2a683bdd916ce2e919a2b01be4"
BASE_TEX = "27e0b07b5c80d1f791691302db0c5f8316eaeba69fcd40ebf1f065ed264c9b03"
BASE_DS = "4fa305c762db737829b5dfa04e8d21618454f54fcfcb2f0fa5c8244c6dbad28e"
PC_INDEX = "3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a"
PC_TEX = "a0b1e95022564e91bc4548386cdb8f56ca5d3dacde1be683007018c42687007c"
SOURCE_REPORT = "c77c0e0b70e3f99d2bcc4add6c6ee1357b05a50db207acfba6347b02e5aa4c52"
def need(ok,msg):
    if not ok: raise ValueError(msg)
def sha(b): return hashlib.sha256(b).hexdigest()
def groups(b):
    need(len(b)>=220 and struct.unpack_from('<I',b)[0]==52,'index header')
    offs=struct.unpack_from('<53I',b,4)
    need(offs[0]==216 and offs[-1]==len(b)-4 and struct.unpack_from('<I',b,offs[-1])[0]==1000,'index footer')
    need(all(a<b for a,b in zip(offs,offs[1:])),'index offsets')
    g={}
    for a,c,d in zip(offs[::2],offs[1::2],offs[2::2]):
        n,=struct.unpack_from('<I',b,c)
        need(d-c==4+16*n,'index group extent')
        name=b[a:c].split(b'\0',1)[0].decode('ascii')
        need(name and name not in g and b[a:c]==name.encode().ljust(c-a,b'\0'),'index group name')
        ids=struct.unpack_from('<%dI'%n,b,c+4)
        need(all(a<b for a,b in zip(ids,ids[1:])),'index ID order')
        g[name]={k:struct.unpack_from('<III',b,c+4+4*n+12*i) for i,k in enumerate(ids)}
    return g
def packidx(g):
    out=bytearray(216);struct.pack_into('<I',out,0,52);pos=[]
    for name,rows in g.items():
        pos.append(len(out));out+=name.encode()+b'\0';out+=bytes((-len(out))%4)
        pos.append(len(out));keys=sorted(rows);out+=struct.pack('<I',len(keys));out+=struct.pack('<%dI'%len(keys),*keys)
        for k in keys:out+=struct.pack('<III',*rows[k])
    pos.append(len(out));out+=struct.pack('<I',1000);struct.pack_into('<53I',out,4,*pos)
    need(groups(out)==g,'index roundtrip');return bytes(out)
def record(raw,rows,k):
    o,n,z=rows[k];need(z==0 and n>0 and 4<=o<=len(raw)-n,'record extent');return raw[o:o+n]
def footer(raw,rows):
    end,=struct.unpack_from('<I',raw);need(4<=end<len(raw) and len(raw)%32==0,'ARC extent')
    count,=struct.unpack_from('<I',raw,end);need(count==len(rows),'ARC count')
    last=4
    for o,n,z in sorted(rows.values()):
        need(z==0 and n>0 and last<=o and o+n<=end,'ARC record overlap or extent');last=o+n
    need(last==end,'ARC data end')
    a=end+4;names={}
    for k in sorted(rows):
        key,o,n=struct.unpack_from('<III',raw,a);a+=12
        need(key==k and rows[k]==(o,n,0),'ARC index disagreement')
        z=raw.find(b'\0',a,min(len(raw),a+240))
        need(z>a and z+9<=len(raw),'ARC name extent')
        names[k]=(raw[a:z],raw[z+1:z+9]);a=z+9
    need(len(raw)-a<32 and not any(raw[a:]),'ARC footer padding')
    return end,names
def packfooter(rows,names,end):
    f=bytearray(struct.pack('<I',len(rows)))
    for k in sorted(rows):
        o,n,_=rows[k];name,stamp=names[k]
        need(len(stamp)==8,'ARC timestamp')
        f.extend(struct.pack('<III',k,o,n)+name+b'\0'+stamp)
    f.extend(bytes((-end-len(f))%32));return f
def texmeta(raw):
    need(raw[:4]==b'TXFL','TXFL magic')
    z=raw.index(0,4);name=raw[4:z]
    kind,w,h,metric,n=struct.unpack_from('<B2IfI',raw,z+1)
    need(0<w<=8192 and 0<h<=8192 and 0<n<=14,'TXFL dimensions')
    a=z+18+4*n
    flag,size=struct.unpack_from('<BI',raw,a);d=raw[a+5:]
    need(flag==0 and len(d)==size and d[:4]==b'DDS ' and len(d)>=128,'DDS extent')
    hdr=struct.unpack_from('<31I',d,4)
    need((hdr[3],hdr[2])==(w,h),'DDS dimensions')
    return name,kind,w,h,n,hdr[19:26],hdr[27:29]
def decision(a,b):
    n,kind,w,h,m,fmt,cap=a;N,K,W,H,M,F,C=b
    if n.upper()!=N.upper():return 'name_mismatch'
    if n.lower().startswith((b'ui_',b'hud_',b'frontend_',b'system_',b'font')):return 'PC_UI_preserved'
    if (kind,fmt,cap)!=(K,F,C):return 'format_or_kind_mismatch'
    if W*h!=H*w:return 'aspect_mismatch'
    if W<w or H<h or M<m:return 'lower_or_incomplete'
    if (w,h)==(W,H):return 'same_resolution'
    return 'upgrade'
def decode_dataset(raw,index,key):
    need(len(raw)>=14 and len(raw)<=160<<20 and raw[:9]==bytes(9),'PC dataset envelope')
    at=9
    def u32():
        nonlocal at
        v,=struct.unpack_from('<I',raw,at);at+=4;return v
    def string():
        nonlocal at
        z=raw.find(b'\0',at,min(len(raw),at+512));need(z>at,'dataset string');s=raw[at:z];at=z+1;return s
    import zlib
    n=u32();name=string()
    need(n<=26 and zlib.crc32(name.upper())==key,'dataset identity')
    lookup={g.lower():g for g in index};seen=set();data=[]
    for _ in range(n):
        label=string();group=lookup.get(label.decode('ascii').lower());need(group and group not in seen,'dataset group');seen.add(group)
        count=u32();need(count<=len(index[group]),'dataset count');ids=set();rs=[]
        for _ in range(count):
            rid,size,z=u32(),u32(),u32()
            need(rid not in ids and rid in index[group] and index[group][rid][1]==size and size>0 and not z and at+size<=len(raw),'dataset entry')
            ids.add(rid);rs.append((rid,raw[at:at+size]));at+=size
        data.append((label,group,rs))
    need(at==len(raw),'dataset tail');return name,data
def encode_dataset(name,data):
    out=bytearray(bytes(9)+struct.pack('<I',len(data))+name+b'\0')
    for label,_,rs in data:
        out+=label+b'\0'+struct.pack('<I',len(rs))
        for k,p in rs:out+=struct.pack('<III',k,len(p),0)+p
    need(len(out)<=160<<20,'dataset size');return bytes(out)
def main(base_index,base_tex,base_ds,pc_index,pc_tex,source_report,bank,out):
    from collections import Counter
    from contextlib import ExitStack
    paths=[Path(x).resolve() for x in (base_index,base_tex,base_ds,pc_index,pc_tex,source_report,bank,out)]
    base_index,base_tex,base_ds,pc_index,pc_tex,source_report,bank,out=paths
    need(not out.exists() and all(out!=x and out not in x.parents and x not in out.parents for x in paths[:-1]),'fresh private output required')
    ib=base_index.read_bytes();pb=pc_index.read_bytes();rb=source_report.read_bytes()
    need((sha(ib),sha(pb),sha(rb))==(BASE_INDEX,PC_INDEX,SOURCE_REPORT),'source index/report identity')
    g=groups(ib);pg=groups(pb)
    rep=json.loads(rb);records={r['id']:r for r in rep['stream_records']+rep['standalone_records']}
    need(len(records)==6669 and len(g['Textures'])==7305,'source inventory')
    common=sorted(set(pg['Textures'])&set(records))
    need(len(common)==729,'shared texture inventory')
    with ExitStack() as stack:
        def mapped(path,pin):
            f=stack.enter_context(path.open('rb'));m=stack.enter_context(mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ));need(sha(m)==pin,'ARC identity: '+str(path));return m
        t=mapped(base_tex,BASE_TEX);d=mapped(base_ds,BASE_DS);pc=mapped(pc_tex,PC_TEX)
        te,tn=footer(t,g['Textures']);de,dn=footer(d,g['Datasets']);pe,pn=footer(pc,pg['Textures'])
        selected={};audit=[];count=Counter()
        for k in common:
            p=record(pc,pg['Textures'],k);need(p==record(t,g['Textures'],k),'base PC texture differs')
            choices=[bank/f'{k:08x}.txfl',bank/'native'/f'{k:08x}.txfl',bank/'standalone'/f'{k:08x}.txfl']
            path=next((f for f in choices if f.is_file()),None);need(path is not None,'missing source bank record')
            x=path.read_bytes();need(sha(x)==records[k]['native_sha256'],'native source digest')
            try:
                a,b=texmeta(p),texmeta(x);reason=decision(a,b)
                detail={'pc_dimensions':list(a[2:5]),'xbox_dimensions':list(b[2:5])}
            except (ValueError,struct.error):
                reason='noncanonical_TXFL';detail={}
            if reason=='upgrade':selected[k]=x
            count[reason]+=1
            audit.append({'id':k,'name':records[k]['name'],'decision':reason,'pc_sha256':sha(p),'xbox_sha256':sha(x),'gamma_rgb':records[k].get('xenos_gamma_rgb',records[k].get('gamma_rgb',False)),**detail})
        need(count['upgrade']==98,'HD witness inventory')
        # Compact new ARC: exactly one record for each ID; no stale payloads
        # for any upgraded record, even in the unindexed payload region.
        out.parent.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
            stage=Path(tmp)/'candidate';stage.mkdir()
            tg={};newds={};changes=Counter();changed_ids=[]
            with (stage/'TEXTURES.ARC').open('w+b') as w:
                w.write(bytes(4))
                for k,(off,n,z) in sorted(g['Textures'].items(),key=lambda i:i[1][0]):
                    raw=selected[k] if k in selected else record(t,g['Textures'],k)
                    tg[k]=(w.tell(),len(raw),0);w.write(raw)
                end=w.tell();w.write(packfooter(tg,tn,end));w.seek(0);w.write(struct.pack('<I',end))
            newg={**g,'Textures':tg}
            with (stage/'DATASETS.ARC').open('w+b') as w:
                w.write(bytes(4))
                for k in sorted(g['Datasets'],key=lambda k:g['Datasets'][k][0]):
                    raw=record(d,g['Datasets'],k);name,data=decode_dataset(raw,g,k)
                    need(encode_dataset(name,data)==raw,'base dataset roundtrip')
                    changed=False
                    for i,(label,group,rs) in enumerate(data):
                        if group!='Textures':continue
                        for j,(rid,payload) in enumerate(rs):
                            if rid not in selected:continue
                            need(payload==record(t,g[group],rid),'embedded texture payload differs from canonical base')
                            rs[j]=(rid,selected[rid]);changes['texture_occurrences']+=1;changed=True
                    if changed:
                        raw=encode_dataset(name,data);changed_ids.append(k)
                    need(decode_dataset(raw,newg,k)==(name,data),'updated dataset roundtrip')
                    newds[k]=(w.tell(),len(raw),0);w.write(raw)
                end=w.tell();w.write(packfooter(newds,dn,end));w.seek(0);w.write(struct.pack('<I',end))
            newg['Datasets']=newds
            (stage/'index.ind').write_bytes(packidx(newg))
            with (stage/'TEXTURES.ARC').open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as final:
                footer(final,tg)
                for k in tg:
                    need(record(final,tg,k)==(selected[k] if k in selected else record(t,g['Textures'],k)),'texture readback')
                texdigest=sha(final)
            with (stage/'DATASETS.ARC').open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as final:
                footer(final,newds)
                occurrences=0
                for k in newds:
                    _,data=decode_dataset(record(final,newds,k),newg,k)
                    for _,group,rs in data:
                        if group=='Textures':
                            for rid,payload in rs:
                                if rid in selected:
                                    need(payload==selected[rid],'stale embedded selected texture');occurrences+=1
                need(occurrences==changes['texture_occurrences'],'embedded occurrence coverage')
                dsdigest=sha(final)
            report={'format':'HulkPC-HD-priority-candidate-v1','shared_examined':len(common),'counts':dict(count),'texture_ids':len(tg),'dataset_ids':len(newds),'dataset_changed':len(changed_ids),'dataset_changed_ids':changed_ids,'embedded_replacements':dict(changes),'selected_ids':sorted(selected),'files':{'TEXTURES.ARC':texdigest,'DATASETS.ARC':dsdigest,'index.ind':sha((stage/'index.ind').read_bytes())},'runtime_verified':False,'installation_approved':False,'gamma_runtime_verified':False,'all_models_hd':False,'records':audit}
            (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n')
            stage.rename(out)
    return report
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for arg in ('base-index','base-tex','base-ds','pc-index','pc-tex','source-report','bank','out'):p.add_argument('--'+arg,type=Path,required=True)
    a=p.parse_args();print(json.dumps({k:v for k,v in main(**vars(a)).items() if k!='records'},indent=2))
