#!/usr/bin/env python3
"""Recover HD RGB for existing opaque PC BC1 textures from Xbox BC3.

This is a PC-compatibility bank, not a full Xbox material port. The source
BC3 is retained unchanged in the owner archive for future native SM3 use.
No source alpha, gamma semantics, material or installation is claimed ported.
"""
import argparse
import hashlib
import json
import mmap
from pathlib import Path
import struct
import tempfile
import zipfile
import numpy as np

from stage_hd_priority_generation import PC_INDEX, PC_TEX, groups, footer, record, texmeta, need

REPORT_SHA='af9e46bf7c1abde42d0dcb504661a8064d7daa7e0527aa8d25c4c28b8b2e4876'
BANK_SHA='74eb162782b4eb0fbef2f938262636ed42adb9ea242f28f5a1eb106d65fe7b45'
BC1=int.from_bytes(b'DXT1','little')
BC3=int.from_bytes(b'DXT5','little')


def sha(raw):
    return hashlib.sha256(raw).hexdigest()


def mips(raw, fourcc):
    name,kind,w,h,n,fmt,caps=texmeta(raw)
    need(kind in (0,1) and caps==(0,0) and fmt==(4,fourcc,0,0,0,0,0),'2D BC format')
    z=raw.index(0,4);p=z+18+4*n
    dds=raw[p+5:];hdr=struct.unpack_from('<31I',dds,4)
    need(hdr[0]==124 and hdr[18]==32 and hdr[6]==n and hdr[5]==0,'DDS header')
    sizes=struct.unpack_from('<%dI'%n,raw,z+18)
    size=8 if fourcc==BC1 else 16
    at=128;levels=[]
    for length in sizes:
        nx,ny=(w+3)//4,(h+3)//4
        need(length==nx*ny*size and at+length<=len(dds),'BC mip extent')
        levels.append((w,h,dds[at:at+length]));at+=length
        w,h=max(1,w//2),max(1,h//2)
    need(at==len(dds),'DDS mip coverage')
    return z,p,dds,levels


def blocks(raw):
    # Explicit little-endian lanes; independent of host integer order.
    return np.frombuffer(raw,dtype=np.dtype([('a','<u2'),('b','<u2'),('codes','<u4')]))


def opaque_bc1(w,h,raw):
    b=blocks(raw);codes=b['codes'][:,None]
    transparent=(b['a']<=b['b'])[:,None]&(((codes>>np.arange(0,32,2,dtype='u4'))&3)==3)
    nx,ny=(w+3)//4,(h+3)//4
    valid=transparent.reshape(ny,nx,4,4).transpose(0,2,1,3).reshape(ny*4,nx*4)[:h,:w]
    return not bool(valid.any())


def colors(raw, force_four):
    """Decode standard RGB565 endpoint expansion and integer interpolation.
    Compare every RGB texel, including padded block lanes, independently of
    the endpoint/index rewrite. D3D9 hardware parity remains a separate test.
    """
    b=blocks(raw)
    def expand(v):
        r=(v>>11)&31;g=(v>>5)&63;bl=v&31
        return np.stack(((r<<3)|(r>>2),(g<<2)|(g>>4),(bl<<3)|(bl>>2)),axis=-1)
    a,c=expand(b['a']),expand(b['b'])
    four=(b['a']>b['b'])[:,None] if not force_four else np.ones((len(b),1),dtype=bool)
    p2=np.where(four,(2*a+c)//3,(a+c)//2)
    p3=np.where(four,(a+2*c)//3,0)
    pal=np.stack((a,c,p2,p3),axis=1)
    code=(b['codes'][:,None]>>np.arange(0,32,2,dtype='u4'))&3
    return pal[np.arange(len(b))[:,None],code]


def bc3_rgb_to_opaque_bc1(raw):
    need(len(raw)>0 and len(raw)%16==0,'BC3 block extent')
    # BC3 always uses four-color RGB interpolation. BC1 only does so for
    # c0>c1. Swap unequal reversed endpoints and XOR every 2-bit index
    # with 1; equal endpoints represent a single color, so use index 0.
    color=np.frombuffer(raw,dtype='u1').reshape(-1,16)[:,8:].copy().tobytes()
    source=blocks(color);dest=source.copy()
    swap=source['a']<source['b'];equal=source['a']==source['b']
    dest['a'][swap]=source['b'][swap];dest['b'][swap]=source['a'][swap]
    dest['codes'][swap]=source['codes'][swap]^np.uint32(0x55555555)
    dest['codes'][equal]=0
    result=dest.tobytes()
    need(np.array_equal(colors(color,True),colors(result,False)),'RGB decode drift')
    return result,int(swap.sum()),int(equal.sum())


def convert(pc,xbox):
    a,b=texmeta(pc),texmeta(xbox)
    n,k,w,h,m,fmt,cap=a;N,K,W,H,M,F,C=b
    need(n.upper()==N.upper() and k==K and cap==C==(0,0),'name/kind/caps mismatch')
    need(not n.lower().startswith((b'ui_',b'hud_',b'frontend_',b'system_',b'font')),'PC UI owner')
    need(fmt==(4,BC1,0,0,0,0,0) and F==(4,BC3,0,0,0,0,0),'requires PC BC1 and Xbox BC3')
    need(W*h==H*w and W>=w and H>=h and M>=m and (W,H)!=(w,h),'HD extent mismatch')
    _,_,_,pc_levels=mips(pc,BC1)
    need(all(opaque_bc1(w0,h0,data) for w0,h0,data in pc_levels),'PC alpha not opaque')
    z,p,dds,source=mips(xbox,BC3)
    levels=[];swapped=equal=texels=0
    for w0,h0,data in source:
        new,s,e=bc3_rgb_to_opaque_bc1(data)
        need(opaque_bc1(w0,h0,new),'generated alpha not opaque')
        levels.append(new);swapped+=s;equal+=e;texels+=w0*h0
    header=bytearray(dds[:128]);struct.pack_into('<I',header,4+20*4,BC1)
    struct.pack_into('<I',header,4+4*4,len(levels[0]))
    native_dds=bytes(header)+b''.join(levels)
    result=xbox[:z+18]+struct.pack('<%dI'%M,*(len(v) for v in levels))+struct.pack('<BI',0,len(native_dds))+native_dds
    need(texmeta(result)==(N,K,W,H,M,fmt,C),'native TXFL identity')
    _,_,_,check=mips(result,BC1)
    need([v[2] for v in check]==levels,'native mip readback')
    return result,dict(swapped_blocks=swapped,equal_endpoint_blocks=equal,visible_texels=texels,mips=M)


def build(pc_index,pc_tex,report,bank,out):
    pc_index,pc_tex,report,bank,out=map(lambda p:Path(p).resolve(),(pc_index,pc_tex,report,bank,out))
    root=Path(__file__).resolve().parents[2]
    need(not out.exists() and out!=root and root not in out.parents and
         all(p.is_file() and out not in p.parents for p in (pc_index,pc_tex,report,bank)),'private new output required')
    ib=pc_index.read_bytes();rb=report.read_bytes()
    need(sha(ib)==PC_INDEX and sha(rb)==REPORT_SHA,'original index/HD report identity')
    with bank.open('rb') as f:need(hashlib.file_digest(f,'sha256').hexdigest()==BANK_SHA,'source bank identity')
    pg=groups(ib);rows=json.loads(rb)['records']
    need(len(rows)==729 and len({r['id'] for r in rows})==729,'source report census')
    out.parent.mkdir(parents=True,exist_ok=True)
    with pc_tex.open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as pc,zipfile.ZipFile(bank) as xb,tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        need(sha(pc)==PC_TEX,'original PC texture archive identity');footer(pc,pg['Textures'])
        need(len(xb.namelist())==len(set(xb.namelist()))==729,'source ZIP census')
        folder=Path(tmp)/'candidate';folder.mkdir();data=folder/'pc_compatible';data.mkdir()
        accepted=[];deferred=[]
        for row in rows:
            if row['decision']!='format_or_kind_mismatch':continue
            k=row['id'];name=f'{k:08x}.txfl';p=record(pc,pg['Textures'],k);x=xb.read(name)
            need(sha(p)==row['pc_sha256'] and sha(x)==row['xbox_sha256'],'texture source identity')
            try:payload,stats=convert(p,x)
            except (ValueError,struct.error) as exc:deferred.append(dict(id=k,name=row['name'],reason=str(exc)));continue
            (data/name).write_bytes(payload)
            accepted.append(dict(id=k,name=row['name'],pc_sha256=row['pc_sha256'],source_bc3_sha256=row['xbox_sha256'],native_sha256=sha(payload),bytes=len(payload),gamma_rgb=row['gamma_rgb'],**stats))
        need(len(accepted)+len(deferred)==74,'format mismatch census')
        result=dict(format='HulkPC-HD-BC1-RGB-compatibility-v1',source_bank_sha256=BANK_SHA,source_report_sha256=REPORT_SHA,
                    accepted=len(accepted),deferred=len(deferred),records=accepted,rejected=deferred,
                    source_alpha_preserved_in_original_bank=True,pc_alpha_opaque=True,rgb_recompression=False,
                    runtime_verified=False,gamma_runtime_verified=False,installation_approved=False)
        (folder/'report.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8');folder.rename(out)
    return result


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('pc-index','pc-tex','report','bank','out'):p.add_argument('--'+n,type=Path,required=True)
    args=p.parse_args();r=build(**vars(args));print(json.dumps({k:v for k,v in r.items() if k not in ('records','rejected')},indent=2))
