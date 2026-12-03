#!/usr/bin/env python3
"""Typed original EoR skeleton migration, private append-only PC candidate.
Preserves existing PC skeletons, verifies every original record including
attachment transforms and empty skeletons. Does not certify animation parity
for different shared skeletons or install files.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import sys
import tempfile
import zlib

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'bridge'/'tools'))
import build_hulk_pc_bridge as world
import audit_pc_world_witnesses as evidence

PC_INDEX='3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a'
XB_INDEX='ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
PC_ARC='4b2c6d1c4989744cce4eff39f63343f982a38718e71b7d2dec9b4e4136e24a02'
XB_ARC='f6b95d9e66b65b80a3a5bf3f8bd13d2f28739f832ebd0533ab97a46ef0b373ae'
SKY=0x7e17163e
SKY_PC='b919e14e7d4ea828ccf3a2f265c8cb5b6a4261bb019a31a64e66feee48e0899b'
SKY_XB='3b149c9c0274747882545c7df03b8515ade002b7eab79d571d8f62c773ceb78b'


def need(ok,msg):
    if not ok:raise ValueError(msg)


def sha(raw):return hashlib.sha256(raw).hexdigest()


def finite(words):
    return all(math.isfinite(struct.unpack('<f',struct.pack('<I',w))[0]) for w in words)


def decode(raw,endian,key):
    need(endian in ('<','>') and 29<=len(raw)<=4<<20,'skeleton extent')
    at=0
    def read(fmt):
        nonlocal at
        n=struct.calcsize(endian+fmt);need(n<=len(raw)-at,'truncated skeleton field')
        v=struct.unpack_from(endian+fmt,raw,at);at+=n;return v
    def string():
        nonlocal at
        end=raw.find(b'\0',at,min(at+240,len(raw)))
        need(end>at and all(32<=b<127 for b in raw[at:end]),'skeleton name')
        v=raw[at:end];at=end+1;return v
    name=string()
    need(zlib.crc32(name.upper())==key or (key==0x21e3a96c and name==b'hulk_front-end_model'),'skeleton identity')
    n,=read('I');need(n<=4096,'bone count');nodes=[]
    for i in range(n):
        parent,count=read('iI');need((parent==-1 if i==0 else 0<=parent<i) and count<=n,'bone hierarchy')
        children=read(f'{count}I');need(all(i<j<n for j in children) and len(set(children))==count,'child indices')
        transform=read('7I');flag,=read('B');matrices=read('32I');bone=string()
        need(flag in (0,1) and finite(transform+matrices),'bone transform')
        nodes.append((parent,children,transform,flag,matrices,bone))
    for i,node in enumerate(nodes):
        need(tuple(j for j,v in enumerate(nodes) if v[0]==i)==node[1],'parent/child disagreement')
    bounds=read('5I');need(finite(bounds),'skeleton bounds')
    count,=read('I');need(count<=4096,'attachment count');attachments=[];names=set()
    for _ in range(count):
        key,=read('I');label=string();parent,*matrix=read('17I')
        need(parent<n and key==zlib.crc32(label.upper()) and key not in names and finite(matrix),'attachment identity/transform')
        names.add(key);attachments.append((key,label,parent,tuple(matrix)))
    need(at==len(raw),'unexpected skeleton tail')
    return name,tuple(nodes),bounds,tuple(attachments)


def encode(decoded,endian):
    name,nodes,bounds,attachments=decoded
    out=bytearray(name+b'\0');pack=lambda fmt,*v:out.extend(struct.pack(endian+fmt,*v))
    pack('I',len(nodes))
    for parent,children,transform,flag,matrices,bone in nodes:
        pack('iI',parent,len(children));pack(f'{len(children)}I',*children)
        pack('7I',*transform);pack('B',flag);pack('32I',*matrices);out.extend(bone+b'\0')
    pack('5I',*bounds);pack('I',len(attachments))
    for key,label,parent,matrix in attachments:
        pack('I',key);out.extend(label+b'\0');pack('17I',parent,*matrix)
    return bytes(out)


def xbox_directory(raw,rows):
    end=struct.unpack_from('<I',raw)[0];need(4<=end<=len(raw)-4,'Xbox directory extent')
    n,=struct.unpack_from('>I',raw,end);need(n==len(rows),'Xbox directory count')
    previous=4
    for off,size,reserved in sorted(rows.values()):
        need(not reserved and size and previous<=off and off+size<=end,'Xbox record extent');previous=off+size
    need(previous==end,'Xbox directory offset')
    names={};at=end+4;last=-1
    for _ in range(n):
        need(at+12<=len(raw),'Xbox directory record')
        key,off,size=struct.unpack_from('>III',raw,at);at+=12
        z=raw.find(b'\0',at,min(at+240,len(raw)));need(z>at and z+13<=len(raw),'Xbox directory name')
        name=raw[at:z];at=z+13
        need(last<key and rows.get(key)==(off,size,0) and (zlib.crc32(name.upper())==key or (key==0x21e3a96c and name==b'hulk_front-end_model')),'Xbox directory identity')
        last=key;names[key]=name
    need(len(raw)%32==0 and len(raw)-at<32 and not any(raw[at:]),'Xbox directory padding')
    return names


def prepare(pc_index,pc_arc,xbox_index,xbox_arc,out):
    files=[Path(p).read_bytes() for p in (pc_index,pc_arc,xbox_index,xbox_arc)]
    need(tuple(map(sha,files))==(PC_INDEX,PC_ARC,XB_INDEX,XB_ARC),'original skeleton generation')
    pi,pa,xi,xa=files;pg=world.parse_index(pi);pr=dict(pg)['Skeletons'];xr=evidence.groups(xi,'>')['Skeletons']
    end,names=world.parse_arc_footer(pa,pr);need(world.pack_arc_footer(pr,names,end)==pa[end:],'PC footer roundtrip')
    xn=xbox_directory(xa,xr);decoded=[];payloads={};counts=[]
    for rows,raw,e,other in ((pr,pa,'<','>'),(xr,xa,'>','<')):
        records={};bones=attachments=0
        for key in rows:
            src=evidence.record(raw,rows,key);d=decode(src,e,key);converted=encode(d,other)
            need(encode(d,e)==src and decode(converted,other,key)==d and encode(decode(converted,other,key),e)==src,'skeleton roundtrip')
            records[key]=d;bones+=len(d[1]);attachments+=len(d[3])
            if e=='>':payloads[key]=converted
        decoded.append(records);counts.append({'records':len(records),'bones':bones,'attachments':attachments})
    p,x=decoded;common=p.keys()&x.keys();new=x.keys()-p.keys()
    need(len(common)==97 and len(new)==22,'skeleton inventory')
    need(sha(evidence.record(pa,pr,SKY))==SKY_PC and sha(evidence.record(xa,xr,SKY))==SKY_XB and p[SKY]==x[SKY] and len(x[SKY][1])==30,'sky skeleton parity')
    rows=dict(pr);result=bytearray(pa[:end])
    for key in sorted(new):
        data=payloads[key];need(xn[key]==x[key][0],'new skeleton name')
        rows[key]=(len(result),len(data),0);result.extend(data);names[key]=(xn[key],b'\0'*8)
    directory=len(result);result.extend(world.pack_arc_footer(rows,names,directory));struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,rows)
    need(result[4:end]==pa[4:end] and all(rows[k]==v for k,v in pr.items()),'PC skeleton changed')
    groups=[(n,rows if n=='Skeletons' else r) for n,r in pg];index=world.pack_index(groups)
    need(world.parse_index(index)==groups,'skeleton index roundtrip')
    report={'format':'HulkPC-skeleton-additions-v1','pc':counts[0],'xbox':counts[1],
            'shared':len(common),'identical_shared':sum(p[k]==x[k] for k in common),'added':len(new),
            'sky_skeleton_verified':True,'sky_bones':30,'files':{'SKELETON.ARC':sha(result),'index.ind':sha(index)},
            'shared_pc_preserved':True,'runtime_verified':False,'installation_approved':False}
    out=Path(out).resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and out!=root and root not in out.parents,'private new output required')
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        (data/'SKELETON.ARC').write_bytes(result);(data/'index.ind').write_bytes(index)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('pc-index','pc-arc','xbox-index','xbox-arc','out'):p.add_argument('--'+n,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.pc_index,a.pc_arc,a.xbox_index,a.xbox_arc,a.out),indent=2))
