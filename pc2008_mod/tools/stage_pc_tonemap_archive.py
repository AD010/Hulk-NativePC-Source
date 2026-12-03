#!/usr/bin/env python3
"""Convert the original Xbox tone-map curve corpus into a private PC ARC.
All shared records must be identical after typed endian conversion.
Preserve every existing PC record, footer metadata and index extent.
"""
import argparse
import hashlib
import json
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
PC_ARC='be233080f34cbd305758f6f0dbace07436b695ba952a1dc9534668f14029e511'
XB_ARC='4d8504e59e12df1c930f18b5ff45aa2091d038bc96ea69e3b61bf418a47c816e'
NEW=0x02d1f8a0


def need(ok,reason):
    if not ok:raise ValueError(reason)


def sha(data):return hashlib.sha256(data).hexdigest()


def decode(data,endian,key):
    need(endian in ('<','>') and 20<=len(data)<=4096,'curve extent')
    stop=data.find(b'\0',0,128)
    need(stop>0 and zlib.crc32(data[:stop].upper())==key,'curve identity')
    name=data[:stop];at=stop+1
    need(all(32<=b<127 for b in name) and at+5<=len(data),'curve header')
    flag=data[at];count,=struct.unpack_from(endian+'I',data,at+1);at+=5
    need(flag in (0,1) and count in (4,5),'curve header values')
    channels=[]
    for _ in range(count):
        need(at+4<=len(data),'point count extent')
        n,=struct.unpack_from(endian+'I',data,at);at+=4
        need(n in (2,3,5) and at+4*n<=len(data),'point extent')
        values=struct.unpack_from(endian+str(2*n)+'H',data,at);at+=4*n
        need(all(v<=255 for v in values),'point range')
        channels.append(values)
    need(at==len(data),'curve trailing bytes')
    return name,flag,tuple(channels)


def encode(curve,endian):
    name,flag,channels=curve
    out=bytearray(name+b'\0'+bytes([flag])+struct.pack(endian+'I',len(channels)))
    for v in channels:out.extend(struct.pack(endian+'I'+str(len(v))+'H',len(v)//2,*v))
    return bytes(out)


def xbox_names(raw,rows):
    end=struct.unpack_from('<I',raw)[0];need(4<=end<=len(raw)-4,'Xbox directory extent')
    n,=struct.unpack_from('>I',raw,end);need(n==len(rows),'Xbox directory count')
    last=4
    for off,size,reserved in sorted(rows.values()):
        need(not reserved and size and last<=off and off+size<=end,'Xbox record extent');last=off+size
    need(last==end,'Xbox record end')
    names={};at=end+4
    for key,row in sorted(rows.items()):
        need(at+12<=len(raw),'Xbox directory record')
        k,o,n=struct.unpack_from('>III',raw,at);at+=12
        z=raw.find(b'\0',at,min(at+240,len(raw)))
        need(z>at and z+13<=len(raw) and (k,(o,n,0))==(key,row),'Xbox directory identity')
        name=raw[at:z];need(zlib.crc32(name.upper())==key,'Xbox name CRC');names[key]=name;at=z+13
    need(len(raw)%32==0 and len(raw)-at<32 and not any(raw[at:]),'Xbox directory padding')
    return names


def prepare(pc_index,pc_arc,xbox_index,xbox_arc,out):
    pi,pa,xi,xa=[Path(p).read_bytes() for p in (pc_index,pc_arc,xbox_index,xbox_arc)]
    need(tuple(map(sha,(pi,pa,xi,xa)))==(PC_INDEX,PC_ARC,XB_INDEX,XB_ARC),'source tone-map generation')
    pg=world.parse_index(pi);pr=dict(pg)['ToneMapCurves'];xr=evidence.groups(xi,'>')['ToneMapCurves']
    end,names=world.parse_arc_footer(pa,pr);need(world.pack_arc_footer(pr,names,end)==pa[end:],'PC footer roundtrip')
    xn=xbox_names(xa,xr);decoded=[];converted={};stats=[]
    for rows,raw,e in ((pr,pa,'<'),(xr,xa,'>')):
        curves={};channels=points=0
        for key in rows:
            rec=evidence.record(raw,rows,key);d=decode(rec,e,key)
            other='>' if e=='<' else '<';native=encode(d,other)
            need(encode(d,e)==rec and decode(native,other,key)==d,'typed curve roundtrip')
            curves[key]=d;channels+=len(d[2]);points+=sum(len(v)//2 for v in d[2])
            if e=='>':converted[key]=native
        decoded.append(curves);stats.append((len(curves),channels,points))
    p,x=decoded
    need(stats==[(24,116,269),(25,120,281)] and x.keys()-p.keys()=={NEW} and p.keys()<=x.keys(),'corpus coverage')
    need(all(x[k]==v and converted[k]==evidence.record(pa,pr,k) for k,v in p.items()),'shared curve disagreement')
    payload=converted[NEW];need(xn[NEW].lower()==x[NEW][0].lower(),'new curve name')
    result=bytearray(pa[:end]);rows=dict(pr);rows[NEW]=(len(result),len(payload),0);result.extend(payload)
    names[NEW]=(xn[NEW],b'\0'*8);directory=len(result);result.extend(world.pack_arc_footer(rows,names,directory));struct.pack_into('<I',result,0,directory)
    world.parse_arc_footer(result,rows)
    need(result[4:end]==pa[4:end] and all(rows[k]==v for k,v in pr.items()) and decode(evidence.record(result,rows,NEW),'<',NEW)==x[NEW],'packed curve identity')
    groups=[(n,rows if n=='ToneMapCurves' else r) for n,r in pg];idx=world.pack_index(groups)
    need(world.parse_index(idx)==groups,'tone-map index roundtrip')
    out=Path(out).resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and out!=root and root not in out.parents,'private new output required')
    out.parent.mkdir(parents=True,exist_ok=True)
    report={'format':'HulkPC-tonemap-addition-v1','original_pc_records':24,'xbox_records':25,'shared_identical':24,
            'channels':120,'points':281,'added':1,'original_pc_preserved':True,
            'files':{'TONEMAPC.ARC':sha(result),'index.ind':sha(idx)},'runtime_verified':False,'installation_approved':False}
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        (data/'TONEMAPC.ARC').write_bytes(result);(data/'index.ind').write_bytes(idx)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('pc-index','pc-arc','xbox-index','xbox-arc','out'):p.add_argument('--'+n,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.pc_index,a.pc_arc,a.xbox_index,a.xbox_arc,a.out),indent=2))
