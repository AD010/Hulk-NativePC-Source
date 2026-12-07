#!/usr/bin/env python3
"""Private regression fixture, not distributed with source or installed."""
import argparse, hashlib, struct, sys
from pathlib import Path

def need(ok,msg):
    if not ok:raise ValueError(msg)
def sha(b):return hashlib.sha256(b).hexdigest()
def read(p,pin):
    b=Path(p).read_bytes();need(sha(b)==pin,'input identity: '+str(p));return b

def build(root,original,rig,catalog,out):
    sys.path.insert(0,str(root));import reproduce_181 as r
    p=root/'physics818';idx=r.groups(read(root/'index.ind','8e90c46c522a009bc2731fa86183b106aee5f6eb2dd0934942f2ff4754bf9142'),'<')
    xb=r.groups(read(original/'index(3).ind',r.PINS['index(3).ind']),'>')
    # All three physical groups already match the exact variant index.
    variant=r.groups(read(p/'variants/index.ind','79373b10fe5e2f146e61f0935077340bf05e40e313010fb2ea99a24f655097fd'),'<')
    entries=[('Skeletons',rig/'SKELETON(1).ARC','f6b95d9e66b65b80a3a5bf3f8bd13d2f28739f832ebd0533ab97a46ef0b373ae',p/'variants/SKELETON.ARC','2a4905e49d640d1b4e6f54e053d19e0b8c32befbe9e0d507f1262a8b298642d2'),('HavokMopps',p/'HAVOKMOP(1).ARC','0ea4b1d6f9f97eac0f3f3558d8315460d14a34d2bbed01f04a9bd962f802920a',p/'variants/HAVOKMOP.ARC','d7a9a3b701d448369e4bfdd13c78732f9ba61ee6edb346f42caa402f2a217146'),('Havoks',p/'HAVOKS(1).ARC','56311212d509fd2b38366f6aa5756e4efeb081015dff898212d04cce3677fca8',root/'HAVOKS.ARC','f25922c1d3b1128d23e01724c535cbbaeec02035d6ea6464af90bc76cb3cd1f8')]
    archives=[]
    for name,xp,xh,np,nh in entries:
        need(idx[name]==variant[name],'physical index generation');x,n=read(xp,xh),read(np,nh)
        r.xbfooter(x,xb[name]);r.pcfooter(n,idx[name]);archives.append((name,x,n))
    raw=read(catalog,'cc5604816bfee0107c081d85583e73db9360d97928f6215a5c5072435a21b830')
    need(raw[:24]==struct.pack('<8s4I',b'HPHYRES1',1,2719,84,0) and len(raw)==24+2719*84,'catalog extent')
    fixture=bytearray(struct.pack('<8sI',b'PHYFIX01',2719));seen=set()
    for group,source,target,ns,nt,sh,th in struct.iter_unpack('<5I32s32s',raw[24:]):
        name,x,n=archives[group];a,b=r.rec(x,xb[name],source),r.rec(n,idx[name],target)
        need((group,source) not in seen and len(a)==ns and len(b)==nt and hashlib.sha256(a).digest()==sh and hashlib.sha256(b).digest()==th,'actual archive payload')
        seen.add((group,source));fixture.extend(struct.pack('<5I',group,source,target,ns,nt)+a+b)
    need(len(seen)==2719,'fixture census')
    with out.open('xb') as f:f.write(fixture)
    print(len(fixture),sha(fixture))

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('root','original','rig','catalog','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();build(a.root,a.original,a.rig,a.catalog,a.out)
