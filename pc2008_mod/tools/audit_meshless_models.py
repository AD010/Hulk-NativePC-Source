#!/usr/bin/env python3
"""Audit the four source meshless models, including their exact collision footers.
No resource activation or live simulation. Output private test fixture only.
"""
import argparse, json, struct, hashlib, sys
from pathlib import Path

def need(ok,msg):
    if not ok: raise ValueError(msg)
def read(p,pin):
    data=Path(p).read_bytes();need(hashlib.sha256(data).hexdigest()==pin,str(p));return data

def build(root,original,out):
    read(root/'reproduce_181.py','d80df9859c6c0feb0dc1cd7ee9cdefe014af2d55ec416713bd76145e34ce5a4f');sys.path.insert(0,str(root))
    import reproduce_181 as r
    from pc_breakable_collision_inactive_uv import authenticate_pc_image,ROUTES
    need(authenticate_pc_image(read(original/'HULK.EXE',r.PINS['HULK.EXE'])),'retail collision loader')
    pc=r.groups(read(original/'indexPC.ind',r.PINS['indexPC.ind']),'<');xb=r.groups(read(original/'index(3).ind',r.PINS['index(3).ind']),'>')
    g=r.groups(read(root/'index.ind','8e90c46c522a009bc2731fa86183b106aee5f6eb2dd0934942f2ff4754bf9142'),'<')
    xa=read(original/'MODELS.ARC',r.PINS['models/MODELS.ARC']);pa=read(original/'MODELS(1).ARC',r.PINS['models/MODELS(1).ARC']);ma=read(root/'MODELS.ARC','0d9b67aee46e59808f3dd3bde1e544f321b1541008ea682ec76df0dcf695757d')
    r.xbfooter(xa,xb['Models']);r.pcfooter(pa,pc['Models']);r.pcfooter(ma,g['Models'])
    stages=read(root/'physics818/runtime/HSM3BST1.bin','8ae4d7b0cde9bb73f949f5c4f85dbca1436ff55152c628e0047211256126d538')
    rows={}
    for i in range(1709):
        at=24+818*80+i*64;_,m,_,_,_,_,first,count=struct.unpack_from('<8I',stages,at)
        if m and not count:
            need(not first and m not in rows,'meshless stage census');rows[m]=stages[at+32:at+64]
    need(set(rows)=={0x0315e6be,0x0ed05368,0x6acac987,0xf6877c6a},'source meshless IDs')
    # Original PC witnesses for the exact textureless collision body, unused by any mesh.
    retail=set()
    for k in pc['Models']:
        p=r.rec(pa,pc['Models'],k);_,_,off,ms=r.surfaces(p,k,'<',pc['Textures']);_,groups=r.meshes(p,off,'<',ms)
        used={m[0] for group in groups for m in group[3]}
        for i,s in enumerate(ms):
            if i not in used and s['class_id']==0xeeda7df3 and not s['ids'] and s['tail'][:4]==bytes(4):retail.add(s['body'])
    result=[];fixture=bytearray();proof=[]
    for source,digest in sorted(rows.items()):
        alias_name=f'hulkpc_xbmodel_{source:08x}'.encode();target=r.zlib.crc32(alias_name.upper()) if source in pc['Models'] else source
        a=r.rec(xa,xb['Models'],source);b=r.rec(ma,g['Models'],target)
        need(hashlib.sha256(a).digest()==digest,'source catalog digest')
        an,ak,ap,am=r.surfaces(a,source,'>',xb['Textures']);bn,bk,bp,bm=r.surfaces(b,target,'<',g['Textures'])
        ae,ag=r.meshes(a,ap,'>',am);be,bg=r.meshes(b,bp,'<',bm)
        need(bn==(alias_name if source!=target else an) and ak==bk==0 and len(am)==len(bm)==1 and ag==bg and all(not x[3] for x in ag),'meshless owner')
        s,t=am[0],bm[0]
        need(s['name']==t['name'] and s['w'][:8]==t['w'][:8] and s['class_id']==0x5dba1685 and s['body']==bytes.fromhex('000000010000000000000000') and not s['ids'] and not s['tail'],'source collision surface')
        need(t['class_id']==0xeeda7df3 and not t['ids'] and t['tail'][:4]==bytes(4) and (t['class_id'],(),None,t['tail'][4:]) in ROUTES and t['body'] in retail,'native retail material witness')
        # Preserve the complete group envelope, including exact float words.
        need(len(a[ap:ae])%4==1 and len(a[ap:ae])==len(b[bp:be]),'group extent')
        group=struct.pack('<fI',1.,len(ag))
        for gid,bounds,aux,meshes in ag:group+=struct.pack('<i6fIB',gid,*bounds,0,len(aux))+struct.pack('<%dI'%len(aux),*aux)+struct.pack('<I',0)
        need(group==b[bp:be],'native group bytes')
        footer,stats=r.footerconvert(a[ae:],'>','<');need(footer==b[be:] and r.footerconvert(footer,'<','>')==(a[ae:],stats),'collision footer exact roundtrip')
        result.append((source,target,len(b),digest.hex(),r.sha(b)));fixture+=struct.pack('<II',target,len(b))+b
        proof.append(dict(source=f'{source:08x}',target=f'{target:08x}',name=an.decode(),source_sha256=digest.hex(),target_sha256=r.sha(b),bytes=len(b),collision=stats))
    out.mkdir(parents=True,exist_ok=False);(out/'meshless_models.bin').write_bytes(fixture);(out/'report.json').write_text(json.dumps(proof,indent=2)+'\n');print(json.dumps(result,indent=2))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('root','original','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();build(a.root,a.original,a.out)
