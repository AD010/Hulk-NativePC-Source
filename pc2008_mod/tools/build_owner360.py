#!/usr/bin/env python3
"""Extend the verified 413 owner bank through recovered and new models.
Only offline archive identities; all prior model/mesh records preserved.
"""
import argparse,hashlib,json,re,struct,sys
from pathlib import Path
from collections import Counter

def sha(b):return hashlib.sha256(b).hexdigest()
def need(ok,msg):
    if not ok:raise ValueError(msg)
def read(p,h):
    b=Path(p).read_bytes();need(sha(b)==h,'input identity '+str(p));return b
PINS={447:('4ac43c3aa8d7b6e747bce41af00e2c470f1b3abfc709a30362a61a454c05da9f','f1f49b35f679dcf34e82b2b0949f7f9d83c7adc916e55bb879df7190203f9850',810,3280,126,550),360:('5fa4c2f26cfccc319c138a624236482f92aaa7279b8577158334513ebfbb5344','ac4d8567ca7be346a8796100ab542f2d2dc00cd68f01cf999480fee86cb87aa1',812,3302,128,572)}

def build(root,original,index,models,gix,wire,out,generation):
    read(root/'reproduce_181.py','d80df9859c6c0feb0dc1cd7ee9cdefe014af2d55ec416713bd76145e34ce5a4f');sys.path.insert(0,str(root));import reproduce_181 as r
    ip,mp,nm,nr,na,nam=PINS[generation];g=r.groups(read(index,ip),'<');ma=read(models,mp);r.pcfooter(ma,g['Models']);pc=r.groups(read(original/'indexPC.ind',r.PINS['indexPC.ind']),'<');xb=r.groups(read(original/'index(3).ind',r.PINS['index(3).ind']),'>');xa=read(original/'MODELS.ARC',r.PINS['models/MODELS.ARC']);r.xbfooter(xa,xb['Models'])
    bst=read(root/'physics818/runtime/HSM3BST1.bin','8ae4d7b0cde9bb73f949f5c4f85dbca1436ff55152c628e0047211256126d538');gix=read(gix,'ea23cbad5b91f9c687db793d91beabb5cbb252cd3f79ea97f090f358fff55b92');wir=read(wire,'ea924a650020c22097dd3ae6341af7052f6500a53f30245bfea770bac95b36b5');prior=read(root/'owner426/HSM3AOW1.bin','00ad4236012d539ac34c9b30645b45e8b9a0b673e91e061c1360c4117a70eab3')
    sourceids={struct.unpack_from('<I',bst,24+818*80+64*i+4)[0] for i in range(1709)}-{0};need(len(sourceids)==1564,'source model census');maps={int(t['id'],16):int(t['alias'],16) for t in json.loads(read(root/'dataset447/model_alias_report.json','0b58824cf05c9e109e80c211ef1ba25320cb6c0fb70626214da32054373ceb82'))['records']};maps.update({0x03127409:0xd795c091,0x4ef10e9a:0xca18144a,0x9a1b25b3:0x813f9218,0xb77c22ca:0xb6db07b6,0xbbc4e93b:0x9f41d4ba,0xfc448b61:0xded1c7be})
    if generation==360:maps.update({0x60cd3ae6:0x0fc5c7e0,0x96a8171f:0x25fc5d14})
    need(len(maps)==len(set(maps.values()))==na+2,'alias census');mapping={**{k:k for k in sourceids&g['Models'].keys() if k not in pc['Models']},**{n:s for s,n in maps.items()}};need(len(mapping)==nm+4,'model census')
    geometry={};materials={};at=16
    while at<len(wir):
        k,s,c,e,key,slots,h0,h1,n,nt=struct.unpack_from('<10I',wir,at);at+=40+36*n;materials[k,s]=(c,e,key)
    need(at==len(wir) and len(materials)==11622,'material census')
    for at in range(24,len(gix),184):
        v=struct.unpack_from('<12IQ',gix,at);geometry[v[:3]]=(v,gix[at+56:at+88],struct.unpack_from('<32H',gix,at+120))
    rows=[];meshrows=[];fixture=bytearray();stats=Counter()
    for native,source in sorted(mapping.items()):
        p=r.rec(ma,g['Models'],native);x=r.rec(xa,xb['Models'],source);pn,pk,pat,ps=r.surfaces(p,native,'<',g['Textures']);xn,xk,xat,xs=r.surfaces(x,source,'>',xb['Textures']);pe,pg=r.meshes(p,pat,'<',ps);xe,xg=r.meshes(x,xat,'>',xs)
        need(pn==(xn if native==source else f'hulkpc_xbmodel_{source:08x}'.encode()) and pk==xk and len(ps)==len(xs) and len(pg)==len(xg),'model structure');need(r.footerconvert(p[pe:],'<','>')[0]==x[xe:],'collision footer')
        for a,b in zip(ps,xs):need(a['name']==b['name'] and a['w'][:8]==b['w'][:8],'surface identity')
        local=[];sd=bytes.fromhex(sha(x));nd=bytes.fromhex(sha(p))
        for gi,(a,b) in enumerate(zip(pg,xg)):
            need(a[:3]==b[:3] and len(a[3])==len(b[3]),'group identity')
            for mi,(pm,xm) in enumerate(zip(a[3],b[3])):
                need(pm[0]==xm[0] and pm[3:5]==xm[3:5] and pm[7]==xm[7] and r.topology(p,pm,'<')==r.topology(x,xm,'>'),'mesh identity');s=pm[0];pcmat,xbmat=ps[s],xs[s];need(bool(re.fullmatch(rb'[A-Za-z_][A-Za-z0-9_]*',pcmat['name'])),'surface name');geo,dig,pal=geometry[source,gi,mi];need(geo[3:5]==(s,xbmat['class_id']) and geo[6:8]==xm[3:5] and dig==sd and geo[11]==len(xm[7]) and pal[:geo[11]]==xm[7],'source geometry identity');cls,effect,key=materials[source,s];need((cls,key)==(xbmat['class_id'],xbmat['w'][9]),'source material identity');need(pm[4]%3==0 and 3<=pm[4]<=65535 and 3<=pm[3]<=65535,'native mesh count');local.append(struct.pack('<14I',native,source,gi,mi,s,r.zlib.crc32(pcmat['name'].upper()),pcmat['w'][9],pcmat['class_id'],key,cls,effect,pm[3],pm[4],geo[11]))
        if not local:stats['meshless']+=1;continue
        rows.append(struct.pack('<3I',native,source,len(local))+sd+nd);meshrows.extend(local);fixture+=struct.pack('<II',native,len(p))+p;stats['aliases']+=native!=source;stats['alias_meshes']+=len(local) if native!=source else 0
    need(len(rows)==nm and len(meshrows)==nr and stats=={'meshless':4,'aliases':na,'alias_meshes':nam},'owner census')
    oldmodels={v[:4]:v for at in range(24,24+750*76,76) for v in [prior[at:at+76]]};oldmeshes={v[:4]+v[8:16]:v for at in range(24+750*76,len(prior),56) for v in [prior[at:at+56]]};newmodels={v[:4]:v for v in rows};newmeshes={v[:4]+v[8:16]:v for v in meshrows};need(all(newmodels[k]==v for k,v in oldmodels.items()) and all(newmeshes[k]==v for k,v in oldmeshes.items()),'prior owner rows changed')
    data=b'HSM3AOW1'+struct.pack('<4I',1,nm,nr,0)+b''.join(rows)+b''.join(meshrows)
    if generation==447:need(sha(data)=='efcc508954b7c9a4f915053d96ccf3ff64eb40c48e299e5bea3a26f3c8297e47','restored owner generation SHA')
    out.mkdir(parents=True,exist_ok=False);(out/'HSM3AOW1.bin').write_bytes(data);(out/'prepared_models.bin').write_bytes(fixture);report=dict(models=nm,meshes=nr,counts=dict(stats),owner_sha256=sha(data),fixture_sha256=sha(fixture),runtime_verified=False);(out/'report.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('root','original','index','models','gix','wire','out'):p.add_argument('--'+k,type=Path,required=True)
    p.add_argument('--generation',type=int,choices=tuple(PINS),required=True);a=p.parse_args();build(a.root,a.original,a.index,a.models,a.gix,a.wire,a.out,a.generation)
