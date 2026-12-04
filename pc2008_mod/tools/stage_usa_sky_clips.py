#!/usr/bin/env python3
"""Add exact original USA sky and seven missing destruction clips to HD generation.

The packed bitstream is not resampled. Only typed scalar words are converted.
This verifies serialization, track spans, skeleton equality, and dataset copies;
it does not claim a live rendering or physics test.
"""
import argparse, hashlib, json, math, struct, tempfile, mmap, zlib
from pathlib import Path
from stage_hd_priority_generation import groups, packidx, footer, packfooter, record, decode_dataset, encode_dataset, need, sha

SKY=0x7e17163e
CLIPS={SKY:SKY,0x80e1bd17:0x80e1bd17,0x19898a8f:0x19898a8f,0xf3d1db8f:0x6aa080c5,
       0x2aae2934:0x2aae2934,0x373bb1ef:0x373bb1ef,0x8c73128d:0x8c73128d,0x4f8f6af7:0x4f8f6af7}
TAIL=(0x42700000,0x3f800000,253,1,0,0,0x3e19999a,0x3f800000,0,0,0x3f800000,0x3f800000,0x3f800000,0)
PINS={
 'base_index':'e61755614f76795226575c4f42d82e381ea6c80ee480054320b8363afcee74f6',
 'base_datasets':'94eae4e1ec8ff2a2a592cc8da6d89b44b2c197db87b95a685b6a43346208dcf3',
 'native_skeletons':'c695abff162e68141c9dce95c5a53b18049c953a29f2b6112982572b48b6f7f5',
 'pc_index':'3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a',
 'pc_anim':'ff2b0c3423e99602d9301f07657d25ea7064ae6f65d713afd2cd9d347ee06bd4',
 'xb_index':'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
 'xb_anim':'b32efebbe7d07e1675614af25b2e38600633f8588756967980fb1a9b6af96791',
 'xb_skeletons':'f6b95d9e66b65b80a3a5bf3f8bd13d2f28739f832ebd0533ab97a46ef0b373ae'}
def finite(words):
    return all(math.isfinite(struct.unpack('<f',struct.pack('<I',w))[0]) for w in words)
def read_xindex(raw):
    need(sha(raw)==PINS['xb_index'],'USA index identity')
    offs=struct.unpack_from('>53I',raw,4);out={}
    need(offs[0]==216 and offs[-1]==len(raw)-4 and all(a<b for a,b in zip(offs,offs[1:])),'USA index bounds')
    for a,b,c in zip(offs[::2],offs[1::2],offs[2::2]):
        name=raw[a:b].split(b'\0',1)[0].decode('ascii')
        n,=struct.unpack_from('>I',raw,b);need(c-b==4+16*n and name not in out,'USA index group')
        ids=struct.unpack_from(f'>{n}I',raw,b+4)
        need(all(a<b for a,b in zip(ids,ids[1:])),'USA ID order')
        out[name]={k:struct.unpack_from('>III',raw,b+4+4*n+12*i) for i,k in enumerate(ids)}
    return out
def clip(raw,e):
    need(64<len(raw)<=8<<20,'clip extent')
    z=raw.find(b'\0',0,240);need(z>0,'clip name');at=z+1
    def rd(fmt):
        nonlocal at
        size=struct.calcsize(e+fmt);need(size<=len(raw)-at,'clip field bounds')
        v=struct.unpack_from(e+fmt,raw,at);at+=size;return v
    pre=rd('8I');need(pre[1:7]==(0,)*6 and 1<=pre[0]<=100000 and 1<=pre[-1]<=4096,'clip header')
    tracks=rd(f'{pre[-1]*3}i');bounds=rd('6I');n,=rd('I')
    need(n<=len(raw)//4,'constant count')
    constants=rd(f'{n}I');nb,=rd('I');need(1<nb<=len(raw)*8,'bit count')
    words=rd(f'{(nb+31)//32}I');tail=rd('3IB4I2B3II')
    need(at==len(raw) and tail==TAIL and finite(bounds+constants),'clip tail or floats')
    return raw[:z],pre,tracks,bounds,constants,nb,words,tail
def serialize(v,e,name=None):
    nm,pre,tr,bo,c,nb,w,tail=v
    p=lambda fmt,*v:struct.pack(e+fmt,*v)
    return ( (nm if name is None else name)+b'\0'+p('8I',*pre)+p(f'{len(tr)}i',*tr)+
      p('6I',*bo)+p('I',len(c))+p(f'{len(c)}I',*c)+p('I',nb)+p(f'{len(w)}I',*w)+p('3IB4I2B3II',*tail))
def validate(v):
    nm,pre,tr,bo,c,nb,w,tail=v
    # The original PC corpus includes a one-word zero constant table with
    # zero directory entries; otherwise require all three constant lanes.
    need(all(t<0 or t+2<len(c) or (t==0 and c==(0,)) for t in tr),'constant directory')
    bits=int.from_bytes(struct.pack(f'<{len(w)}I',*w),'little')
    def f(o,n):
        need(0<=o and 1<=n<=32 and o+n<=nb,'track bit extent')
        return (bits>>o)&((1<<n)-1)
    starts=sorted((-t,i) for i,t in enumerate(tr) if t<0)
    need(starts and starts[0][0]==1 and f(0,1)==0 and len({o for o,i in starts})==len(starts),'track directory')
    total=0
    for (o,i),(end,_) in zip(starts,starts[1:]+[(nb,-1)]):
        need(i%3 in (0,2),'track type')
        n=f(o,20);dt,tan,amp=(f(o+20+5*j,5) for j in range(3))
        need(1<=n<=pre[0] and 1<=dt<=20 and tan==6 and 10<=amp<=16,'source key layout')
        head=35 if i%3==0 else 227
        stride=dt+tan+3*amp+int(i%3==0)
        need(o+head+n*stride==end,'track span')
        if i%3==2:need(finite(tuple(f(o+35+32*j,32) for j in (1,3,5))),'track bias')
        d=[f(o+head+j*stride,dt) for j in range(n)]
        need(all(d) and sum(d)==pre[0],'track duration')
        total+=n
    return {'channels':len(starts),'keys':total,'bits':nb,'bones':pre[-1]}
def skeleton(raw,e):
    at=0
    def st():
        nonlocal at
        z=raw.find(b'\0',at,min(len(raw),at+240));need(z>at,'skeleton name')
        v=raw[at:z];at=z+1;return v
    def rd(fmt):
        nonlocal at
        n=struct.calcsize(e+fmt);need(n<=len(raw)-at,'skeleton extent')
        v=struct.unpack_from(e+fmt,raw,at);at+=n;return v
    nm=st();n,=rd('I');need(n<=4096,'skeleton count');nodes=[]
    for i in range(n):
        par,count=rd('iI');need(count<=n and (par==-1 if i==0 else 0<=par<i),'skeleton hierarchy')
        ch=rd(f'{count}I');tr=rd('7I');fl,=rd('B');mat=rd('32I');name=st()
        need(fl in (0,1) and finite(tr+mat),'skeleton transform')
        nodes.append((par,ch,tr,fl,mat,name))
    bounds=rd('5I');c,=rd('I');need(c<=4096 and finite(bounds),'skeleton attachments');att=[]
    for _ in range(c):
        k,=rd('I');name=st();v=rd('17I');need(v[0]<n and finite(v[1:]) and zlib.crc32(name.upper())==k,'attachment')
        att.append((k,name,v))
    need(at==len(raw),'skeleton tail')
    return nm,nodes,bounds,att
def prepare(paths,out):
    from contextlib import ExitStack
    paths={k:Path(paths[k]).resolve() for k in PINS};out=Path(out).resolve()
    need(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in paths.values()),'private new output')
    out.parent.mkdir(parents=True,exist_ok=True)
    with ExitStack() as stack,tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        def raw(k):
            f=stack.enter_context(paths[k].open('rb'));m=stack.enter_context(mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ))
            need(sha(m)==PINS[k],'source identity: '+k);return m
        pi=raw('pc_index');xi=raw('xb_index');bi=raw('base_index')
        pg=groups(pi);xg=read_xindex(xi);g=groups(bi)
        pa,xa,ns,xs,d=(raw(k) for k in ('pc_anim','xb_anim','native_skeletons','xb_skeletons','base_datasets'))
        need(g['Animations']==pg['Animations'],'base animation index drift')
        end,names=footer(pa,pg['Animations']);footer(ns,g['Skeletons']);_,dn=footer(d,g['Datasets'])
        rows=dict(g['Animations']);payloads={};report=[]
        # Verify the zero-constant representation against the original PC.
        zero_witness=0
        for k in pg['Animations']:
            try:v=clip(record(pa,pg['Animations'],k),'<')
            except (ValueError,struct.error):continue
            if v[4]==(0,) and all(t<=0 for t in v[2]) and serialize(v,'<')==record(pa,pg['Animations'],k):zero_witness+=1
        need(zero_witness>0,'original PC constant sentinel witness absent')
        for k,sk in CLIPS.items():
            source=record(xa,xg['Animations'],k);v=clip(source,'>');info=validate(v)
            need(zlib.crc32(v[0].upper())==k and serialize(v,'>')==source,'source clip identity')
            s=skeleton(record(xs,xg['Skeletons'],sk),'>');native=skeleton(record(ns,g['Skeletons'],sk),'<')
            need(s==native and len(s[1])==v[1][-1],'skeleton parity')
            nm=v[0]
            if k==SKY:
                old=record(pa,pg['Animations'],k);ov=clip(old,'<');nm=ov[0]
                need(sha(source)=='43fe1a5c2f28b623ce96139536f7a8e656e4be766cf0213aed7a15ecf9685c34' and
                     sha(old)=='c154c535eddb4f247725eb40019d1d7917fe927df22b63412fdb0d502ba72609','sky witness')
                need(ov[1]==v[1] and ov[3:5]==v[3:5] and ov[7]==v[7],'sky source layout')
            else:
                need(k not in rows,'new animation already exists')
                names[k]=(nm,bytes(8))
            payload=serialize(v,'<',nm);back=clip(payload,'<')
            need(serialize(back,'>',v[0])==source and validate(back)==info,'native clip roundtrip')
            if k==SKY:need(sha(payload)=='4fa55a2db01d047735d65be8548c59c553a518586165dbd743ca4d0cc864adca','sky candidate drift')
            payloads[k]=payload
            report.append({'id':f'{k:08x}','name':nm.decode(),'skeleton':f'{sk:08x}',**info,'source_sha256':sha(source),'native_sha256':sha(payload)})
        stage=Path(tmp)/'candidate';stage.mkdir()
        # Compact: no stale copy of the replaced sky clip in the data region.
        with (stage/'ANIMATIO.ARC').open('w+b') as w:
            w.write(bytes(4));rows={}
            for k in sorted(pg['Animations'],key=lambda k:pg['Animations'][k][0])+[k for k in CLIPS if k!=SKY]:
                v=payloads[k] if k in payloads else record(pa,pg['Animations'],k)
                rows[k]=(w.tell(),len(v),0);w.write(v)
            end=w.tell();w.write(packfooter(rows,names,end));w.seek(0);w.write(struct.pack('<I',end))
        ng={**g,'Animations':rows};dsrows={};changed=occurrences=0
        with (stage/'DATASETS.ARC').open('w+b') as w:
            w.write(bytes(4))
            for k in sorted(g['Datasets'],key=lambda k:g['Datasets'][k][0]):
                r=record(d,g['Datasets'],k);name,gs=decode_dataset(r,g,k);need(encode_dataset(name,gs)==r,'base dataset roundtrip')
                n=0
                for _,group,rs in gs:
                    if group!='Animations':continue
                    for j,(rid,old) in enumerate(rs):
                        if rid not in payloads:continue
                        need(old==record(pa,pg['Animations'],rid),'embedded animation differs from original')
                        rs[j]=(rid,payloads[rid]);n+=1
                if n:r=encode_dataset(name,gs);changed+=1;occurrences+=n
                need(decode_dataset(r,ng,k)==(name,gs),'new dataset roundtrip')
                dsrows[k]=(w.tell(),len(r),0);w.write(r)
            end=w.tell();w.write(packfooter(dsrows,dn,end));w.seek(0);w.write(struct.pack('<I',end))
        ng['Datasets']=dsrows;(stage/'index.ind').write_bytes(packidx(ng))
        result={'format':'HulkPC-usa-sky-and-destruction-clips-v1','records':report,'native_animation_count':len(rows),
                'added_animations':7,'sky_replaced':True,'zero_constant_pc_witnesses':zero_witness,
                'dataset_replacements':occurrences,'datasets_changed':changed,'runtime_verified':False,'installation_approved':False,'files':{}}
        for name,group in [('ANIMATIO.ARC','Animations'),('DATASETS.ARC','Datasets')]:
            with (stage/name).open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as m:
                footer(m,ng[group]);result['files'][name]=sha(m)
                if group=='Animations':
                    for k in rows:need(record(m,rows,k)==(payloads[k] if k in payloads else record(pa,pg['Animations'],k)),'animation readback')
                else:
                    count=0
                    for k in dsrows:
                        _,gs=decode_dataset(record(m,dsrows,k),ng,k)
                        for _,gn,rs in gs:
                            if gn=='Animations':
                                for rid,v in rs:
                                    if rid in payloads:need(v==payloads[rid],'stale embedded animation');count+=1
                    need(count==occurrences,'dataset occurrence coverage')
        result['files']['index.ind']=sha((stage/'index.ind').read_bytes())
        (stage/'report.json').write_text(json.dumps(result,indent=2)+'\n')
        stage.rename(out)
    return result
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in (*PINS,'out'):p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(vars(a),a.out),indent=2))
