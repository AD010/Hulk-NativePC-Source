#!/usr/bin/env python3
"""Incrementally extend the authenticated 413 owner bank to candidate 426.
Requires the preserved original archives and reproduce_181 helper. No installation.
The old DATASETS audit remains applicable only to the identical prior DATASETS bytes:
all pre-existing index records are unchanged and new model/QD IDs were absent.
"""
import argparse
from pathlib import Path
import hashlib
import struct
import sys
import json
import re
from collections import Counter

PINS = {
    'helper':'d80df9859c6c0feb0dc1cd7ee9cdefe014af2d55ec416713bd76145e34ce5a4f',
    'base_index':'8e90c46c522a009bc2731fa86183b106aee5f6eb2dd0934942f2ff4754bf9142',
    'base_models':'0d9b67aee46e59808f3dd3bde1e544f321b1541008ea682ec76df0dcf695757d',
    'index':'2b9a5593e71f87528e1c94ad974edfd2c5208716abd5a41b1cf121c783759d6c',
    'models':'442c040ab85970d6eb876d4877ff1a0bfc153262ee07bcef8ba09d9a597a4508',
    'bank':'00ad4236012d539ac34c9b30645b45e8b9a0b673e91e061c1360c4117a70eab3',
    'pc_index':'3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a',
    'xb_index':'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
    'xb_models':'dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c',
    'geometry':'ea23cbad5b91f9c687db793d91beabb5cbb252cd3f79ea97f090f358fff55b92',
    'materials':'ea924a650020c22097dd3ae6341af7052f6500a53f30245bfea770bac95b36b5',
}
PINS431 = {**PINS,
    'base_index':'2b9a5593e71f87528e1c94ad974edfd2c5208716abd5a41b1cf121c783759d6c',
    'base_models':'442c040ab85970d6eb876d4877ff1a0bfc153262ee07bcef8ba09d9a597a4508',
    'index':'fb8ac3a59ce4ae611aaeea00149383cd82f8d1925be33edefd4ac837b3dab6e4',
    'models':'ad63d621e3964181e6ecc90659ac43745072fc490536251c2ee97ec851443954',
    'bank':'c5df62109162fc51157156c0c353ba8d13d2ed53ef0b6deb21d82be88ffca25c',
}
PINS433 = {**PINS,
    'base_index':'fb8ac3a59ce4ae611aaeea00149383cd82f8d1925be33edefd4ac837b3dab6e4',
    'base_models':'ad63d621e3964181e6ecc90659ac43745072fc490536251c2ee97ec851443954',
    'index':'06545f1ffbbde0af2b85d9b2cbf1ff1f7198e5280cf1f787af7010f0c23b9706',
    'models':'ad399fc79867a032b600b0d29fdef420ca85bc16bbe215f7d4b79e4639d1abf2',
    'bank':'535c109ad0fd9378a109becda0ce37c729a8c411adbcb55cfde2315f8aea5095',
}
PINS447 = {**PINS,
    'base_index':'06545f1ffbbde0af2b85d9b2cbf1ff1f7198e5280cf1f787af7010f0c23b9706',
    'base_models':'ad399fc79867a032b600b0d29fdef420ca85bc16bbe215f7d4b79e4639d1abf2',
    'index':'310873047f90fcc6ba034437ac534266a6c843da0526a74e942886d1693ca0f8',
    'models':'0940e365ebf6defb0c18b1ca8fe13fc304a57f9bf3fcb5d3128dfc824724908c',
    'bank':'0afc388a25fd21f53cfa8badb1bae3e72a94ab7becd4fe344052fc3885b6a202',
}
PINS_SHARED447 = {**PINS,
    'base_index':'2ef59bcbf482b23b908ad8f8306486045b16abeac585ba92e5676d6c4ad05565',
    'base_models':'0940e365ebf6defb0c18b1ca8fe13fc304a57f9bf3fcb5d3128dfc824724908c',
    'index':'3f22c435d225483e6e8a90d7db6e55d8131c0e3fbebb646583c917cd626af4bd',
    'models':'f1f49b35f679dcf34e82b2b0949f7f9d83c7adc916e55bb879df7190203f9850',
    'bank':'0390ae3231eb7318e7111096a4727565d47315b1b2b6bc311b6916b6fc58fc1d',
}
SHARED447 = {0xd795c091:0x03127409,0xca18144a:0x4ef10e9a,0x813f9218:0x9a1b25b3,
             0xb6db07b6:0xb77c22ca,0x9f41d4ba:0xbbc4e93b,0xded1c7be:0xfc448b61}
def need(ok, why):
    if not ok: raise ValueError(why)
def sha(b): return hashlib.sha256(b).hexdigest()
def parse_bank(b):
    need(len(b)>=24 and b[:8]==b'HSM3AOW1','owner header')
    version,n,m,z=struct.unpack_from('<4I',b,8)
    need(version==1 and not z and n<=10000 and m<=100000 and len(b)==24+76*n+56*m,'owner extent')
    models={};rows={};pos=24;last=0;counts={};sources=set()
    for _ in range(n):
        row=b[pos:pos+76];k,s,c=struct.unpack_from('<3I',row);pos+=76
        need(k>last and s and s not in sources and c,'model ordering/identity');last=k;sources.add(s);models[k]=row;counts[k]=c
    last=(-1,-1,-1);seen=Counter()
    for _ in range(m):
        row=b[pos:pos+56];r=struct.unpack('<14I',row);pos+=56;k,s,gi,mi=r[:4];key=(k,gi,mi)
        need(key>last and k in models and s==struct.unpack_from('<I',models[k],4)[0],'mesh ordering/owner');last=key;rows[key]=row;seen[k]+=1
    need(dict(seen)==counts,'owner count');return models,rows

def pack_bank(models,rows):
    b=struct.pack('<8s4I',b'HSM3AOW1',1,len(models),len(rows),0)+b''.join(models[k] for k in sorted(models))+b''.join(rows[k] for k in sorted(rows))
    need(parse_bank(b)==(models,rows),'bank roundtrip');return b

def build(args):
    shared=getattr(args,'shared447',False)
    collision=getattr(args,'candidate447',False)
    latest=getattr(args,'candidate433',False)
    extended=getattr(args,'candidate431',False)
    pins=PINS_SHARED447 if shared else PINS447 if collision else PINS433 if latest else PINS431 if extended else PINS
    expected={'models':6,'meshes':15,'vertices':4756,'indices':11154} if shared else {'models':22,'meshes':119,'vertices':10809,'indices':21138} if collision else {'models':2,'meshes':3,'vertices':86,'indices':240} if latest else {'models':6,'meshes':23,'vertices':1028,'indices':1848} if extended else {'models':24,'meshes':77,'vertices':10247,'indices':20610}
    previous=(804,3265) if shared else (782,3146) if collision else (780,3143) if latest else (774,3120) if extended else (750,3043)
    helper=Path(args.helper).resolve();need(sha(helper.read_bytes())==PINS['helper'],'helper identity');sys.path.insert(0,str(helper.parent))
    import reproduce_181 as r
    raw={key:Path(getattr(args,key)).read_bytes() for key in pins if key!='helper'}
    need(all(sha(raw[k])==pins[k] for k in raw),'input identity')
    pc=r.groups(raw['pc_index'],'<');xb=r.groups(raw['xb_index'],'>');old=r.groups(raw['base_index'],'<');new=r.groups(raw['index'],'<')
    need(old.keys()==new.keys() and all(old[k]==new[k] for k in old if k not in ('Models','QuickDatas')),'unrelated index changes')
    for group in ('Models','QuickDatas'):
        need(all(new[group].get(k)==v for k,v in old[group].items()),'old index row changed')
    delta=set(new['Models'])-set(old['Models']);need(len(delta)==expected['models'] and not(delta&pc['Models'].keys()),'new model namespace')
    mapping=SHARED447 if shared else {k:k for k in delta}
    need(set(mapping)==delta and len(set(mapping.values()))==len(delta) and set(mapping.values())<=xb['Models'].keys(),'source namespace')
    if shared:need(not(delta&xb['Models'].keys()) and set(mapping.values())<=pc['Models'].keys(),'shared alias namespace')
    oa,na,xa=raw['base_models'],raw['models'],raw['xb_models'];end,_=r.pcfooter(oa,old['Models']);r.pcfooter(na,new['Models']);r.xbfooter(xa,xb['Models']);need(oa[4:end]==na[4:end],'old payload changed')
    models,rows=parse_bank(raw['bank']);need((len(models),len(rows))==previous,'previous owner census');before=(models.copy(),rows.copy())
    known_sources=set()
    for k,v in models.items():
        source=struct.unpack_from('<I',v,4)[0];known_sources.add(source)
        need(hashlib.sha256(r.rec(na,new['Models'],k)).digest()==v[44:76] and hashlib.sha256(r.rec(xa,xb['Models'],source)).digest()==v[12:44],'old owner payload identity')
    need(not(set(mapping.values())&known_sources),'duplicate source owner')
    geo={};gix=raw['geometry'];need(len(gix)==24+17143*184,'geometry extent')
    for at in range(24,len(gix),184):
        v=struct.unpack_from('<12IQ',gix,at);need(v[:3] not in geo,'duplicate geometry');geo[v[:3]]=(v,gix[at+56:at+88],struct.unpack_from('<32H',gix,at+120))
    mat={};wire=raw['materials'];at=16
    while at<len(wire):
        k,s,c,e,key,slots,h0,h1,n,nt=struct.unpack_from('<10I',wire,at);at+=40
        need((k,s) not in mat and nt<=n<=slots<=512 and at+36*n<=len(wire),'material extent')
        fields=[struct.unpack_from('<9I',wire,at+36*j) for j in range(n)];at+=36*n
        mat[k,s]=(c,e,key,tuple(f[5] for f in fields if f[1]==1))
    need(at==len(wire) and len(mat)==11622,'material census')
    stats=Counter()
    for k in sorted(delta):
        source=mapping[k]
        pr=r.rec(na,new['Models'],k);xr=r.rec(xa,xb['Models'],source);pn,pk,pat,ps=r.surfaces(pr,k,'<',new['Textures']);xn,xk,xat,xs=r.surfaces(xr,source,'>',xb['Textures']);pe,pg=r.meshes(pr,pat,'<',ps);xe,xg=r.meshes(xr,xat,'>',xs)
        if shared:need(pn==f'hulkpc_xbmodel_{source:08x}'.encode() and r.zlib.crc32(pn.upper())==k,'alias model identity')
        else:need(pn==xn,'model name')
        need((pk,len(ps),len(pg))==(xk,len(xs),len(xg)),'model identity')
        need(r.footerconvert(pr[pe:],'<','>')[0]==xr[xe:],'collision footer')
        for p,x in zip(ps,xs):need(p['name']==x['name'] and p['w'][:8]==x['w'][:8],'surface header')
        sd,nd=hashlib.sha256(xr).digest(),hashlib.sha256(pr).digest();local=[]
        for gi,(a,b) in enumerate(zip(pg,xg)):
            need(a[:3]==b[:3] and len(a[3])==len(b[3]),'group identity')
            for mi,(pm,xm) in enumerate(zip(a[3],b[3])):
                need(pm[0]==xm[0] and pm[3:5]==xm[3:5] and pm[7]==xm[7]==() and r.topology(pr,pm,'<')==r.topology(xr,xm,'>'),'mesh identity')
                s=pm[0];p,x=ps[s],xs[s];need(bool(re.fullmatch(rb'[A-Za-z_][A-Za-z0-9_]*',p['name'])),'surface name')
                g,d,pal=geo[source,gi,mi];need(g[3:5]==(s,x['class_id']) and g[6:8]==xm[3:5] and d==sd and not g[11],'source geometry identity')
                c,e,key,tex=mat[source,s];need((c,key,tex)==(x['class_id'],x['w'][9],x['ids']),'source material identity')
                need(p['class_id']==0xbb1a407d and pm[2]==48 and pm[4]%3==0 and 3<=pm[3]<=65535 and 3<=pm[4]<=65535,'native geometry contract')
                # Use the pinned earlier layout recipe, including byte-reversal even
                # for palindromic normal words that cannot distinguish both directions.
                need(xm[1]==bytes.fromhex('0200000c10060010100300142e05001c00050100') and pm[1]==bytes.fromhex('0200000c0403001003050020030501') and xm[2]==32,'witnessed declarations')
                ops=(('position',0,0,12),('reverse',12,16,4),('half',16,20,16),('ones',32,0,16))
                need(r.vertices(xr,xm,pm[2],ops)==pr[pm[6]:pm[6]+pm[2]*pm[3]],'native vertex lane identity')
                row=struct.pack('<14I',k,source,gi,mi,s,r.zlib.crc32(p['name'].upper()),p['w'][9],p['class_id'],key,c,e,pm[3],pm[4],0)
                need((k,gi,mi) not in rows,'duplicate owner');rows[k,gi,mi]=row;local.append(row);stats.update(meshes=1,vertices=pm[3],indices=pm[4])
        need(local,'empty new model');models[k]=struct.pack('<3I',k,source,len(local))+sd+nd;stats['models']+=1
    need(stats==expected,'delta census')
    need(all(models[k]==v for k,v in before[0].items()) and all(rows[k]==v for k,v in before[1].items()),'old owner changed')
    data=pack_bank(models,rows);need(len(models)==previous[0]+expected['models'] and len(rows)==previous[1]+expected['meshes'],'expanded owner census')
    # A new ID cannot occur in a valid prior embedded record: the pinned
    # old index and prior dataset parser require every ID to be present.
    # This is conditional on using the SAME previously audited DATASETS,
    # not a new audit or permission to install arbitrary archives.
    report=dict(models=len(models),mesh_rows=len(rows),preserved_models=len(before[0]),preserved_mesh_rows=len(before[1]),added=dict(stats),bank_bytes=len(data),bank_sha256=sha(data),dataset_reaudit=False,requires_prior_dataset_sha256='a605604b05d25618d120c29615a6ba5511fa26435cddd5064ecc08c5aff5ee89' if shared else 'f4bc67de604e3ac263be6a66be94a98e890e45268bbef5546340a2662792755f',runtime_verified=False,replacement_enabled=False)
    out=Path(args.out);out.mkdir(parents=True,exist_ok=False);(out/'HSM3AOW1.bin').write_bytes(data);(out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in (*PINS,'out'):p.add_argument('--'+k.replace('_','-'),required=True)
    p.add_argument('--candidate431',action='store_true')
    p.add_argument('--candidate433',action='store_true')
    p.add_argument('--candidate447',action='store_true')
    p.add_argument('--shared447',action='store_true')
    build(p.parse_args())
