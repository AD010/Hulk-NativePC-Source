#!/usr/bin/env python3
"""Decode the seven remaining USA gamma-tagged RGBA8 UI textures.

Fetch sign=3 means Xenos PWL gamma, not a different storage layout. Keep
encoded BGRA texels losslessly, record the RGB gamma requirement separately.
These DDS files must NOT be substituted for PC UI resources automatically:
D3D9 sRGB sampling is not the Xenos PWL gamma curve. No runtime approval.
"""
import argparse
import hashlib
import json
import math
import struct
import tempfile
import sys
from pathlib import Path

import numpy as np
import xbox_texture_to_dds as x
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))

INDEX='ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
ARC='fa6506b73759d2b359db70a11d25ebce7da3ee530c59aff43d4b260b2c040b8e'
EXPECTED={0x16ad058f:(32,16),0x1f35529c:(32,32),0x57d8027b:(16,8),
          0x9426d314:(1280,720),0x995ad5dc:(512,256),0xad4b3901:(128,128),
          0xdb78a008:(32,16)}


def sha(data):return hashlib.sha256(data).hexdigest()


def require(ok,reason):
    if not ok:raise ValueError(reason)


def offsets(w,h,pitch):
    """Xenos 2D tiled addresses for 4-byte texels (Xenia texture_address.h)."""
    y,c=np.indices((h,w),dtype=np.int64)
    v=((((y>>5)*(pitch>>5)+(c>>5))<<6)|(((y>>1)&7)<<3)|(c&7))<<2
    bank=(y>>4)&1;pipe=((c>>3)&3)^(((y>>3)&1)<<1)
    addr=((y&1)<<4)|(pipe<<6)|(bank<<11)|(v&15)|(((v>>4)&1)<<5)|(((v>>5)&7)<<8)|((v>>8)<<12)
    return addr//4


def decode(raw,key):
    require(len(raw)>=100 and raw[:4]==b'LFXT','gamma UI envelope')
    z=raw.find(b'\0',4,133);name=raw[4:z];a=z+1
    require(z>4 and x.resource_hash(name)==key and name.startswith(b'ui_') and
            all(33<=v<=126 and v not in (47,92) for v in name),'gamma UI identity')
    d=struct.unpack('>13I',raw[-52:]);w,h=(d[9]&8191)+1,((d[9]>>13)&8191)+1
    require(d[:7]==(3,1,0,0,0,0xffff0000,0xffff0000) and d[8]==6 and d[9]>>26==0 and
            d[10:]==(0xc14,0,0xa00),'gamma UI descriptor')
    pitch=(w+31)&~31;rows=(h+31)&~31;size=pitch*rows*4
    require(d[7]==0x800000fe|((pitch//32)<<22),'gamma UI tiled RGB sign / pitch')
    require(0<w<=8192 and 0<h<=8192,'gamma UI dimensions')
    kind,width,height,metric,count,extent,flag,n1,n2=struct.unpack_from('>B2If2IB2I',raw,a)
    require(kind==1 and (width,height)==(w,h) and count==1 and extent==size and flag==0 and
            math.isclose(metric,math.sqrt(w*h),rel_tol=2e-5,abs_tol=.01),'gamma UI outer metadata')
    start=a+30
    require(n1==size+56 and n2==size+52 and len(raw)==start+size+52,'gamma UI payload extent')
    storage=np.frombuffer(raw,dtype='<u4',offset=start,count=size//4)
    loc=offsets(w,h,pitch).ravel()
    require(loc.size==w*h and int(loc.min())>=0 and int(loc.max())<len(storage) and
            len(np.unique(loc))==len(loc),'gamma UI texel address extent/alias')
    pixels=storage[loc].astype('<u4');repacked=storage.copy();repacked[loc]=pixels
    require(repacked.tobytes()==raw[start:start+size],'gamma UI tiled byte roundtrip')
    # Xenos swizzle Z,Y,X,W and little-endian texel storage map directly to
    # D3D9 A8R8G8B8 bytes. Do not apply a color curve here.
    dds=b'DDS '+struct.pack('<31I',*([124,0x100f,h,w,w*4,0,1]+[0]*11+
             [32,65,0,32,0xff0000,0xff00,0xff,0xff000000]+[0x1000,0,0,0,0]))+pixels.tobytes()
    require(len(dds)==128+w*h*4,'gamma UI DDS extent')
    txfl=b'TXFL'+name+b'\0'+struct.pack('<B2IfIIBI',1,w,h,metric,1,w*h*4,0,len(dds))+dds
    return name,txfl,{'width':w,'height':h,'gamma_rgb':True,'alpha_linear':True,
                      'fetch_signs':[3,3,3,0],'swizzle':[2,1,0,3],
                      'pixel_sha256':sha(pixels.tobytes()),'source_sha256':sha(raw),
                      'native_sha256':sha(txfl)}


def prepare(index,archive,out):
    index,archive,out=map(lambda p:Path(p).resolve(),(index,archive,out));root=Path(__file__).resolve().parents[3]
    require(not out.exists() and all(out!=p and out not in p.parents and p not in out.parents for p in (root,index,archive)),'private new output required')
    ir=index.read_bytes();raw=archive.read_bytes();require(sha(ir)==INDEX and sha(raw)==ARC,'original USA texture generation')
    # USA source index is big-endian; use its original validated reader.
    # Imported lazily so synthetic unit tests need no archive reader.
    from audit_pc_world_witnesses import groups as read_groups, checked_arc, record
    groups=read_groups(ir,'>');checked_arc(raw,groups['Textures'])
    found={};data={};census={}
    for key in sorted(groups['Textures']):
        source=record(raw,groups['Textures'],key);d=struct.unpack('>13I',source[-52:]);tag=(d[8],d[9]>>26,d[7]&1023)
        census[str(tag)]=census.get(str(tag),0)+1
        if tag!=(6,0,0xfe):continue
        name,payload,row=decode(source,key)
        require((row['width'],row['height'])==EXPECTED[key] and x.resource_hash(name+b'_STREAM') not in groups['TexStreams'],'gamma UI inventory')
        found[key]={'id':key,'name':name.decode('ascii'),**row};data[key]=payload
    require(set(found)==set(EXPECTED) and sum(census.values())==6669,'gamma UI corpus census')
    report={'format':'HulkPC-gamma-ui-source-candidate-v1','source_pins':{'index':INDEX,'textures':ARC},
            'records':list(found.values()),'descriptor_census':census,'decoded_gamma_ui':len(data),
            'source_gamma_encoding_preserved':True,'xenos_pwl_runtime_sampling_verified':False,
            'platform_ui_replacement_approved':False,'installation_approved':False}
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';stage.mkdir()
        for key,payload in data.items():(stage/f'{key:08x}.txfl').write_bytes(payload)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n');stage.rename(out)
    return report


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in ('index','archive','out'):p.add_argument('--'+k,type=Path,required=True)
    a=p.parse_args();print(json.dumps(prepare(a.index,a.archive,a.out),indent=2))
