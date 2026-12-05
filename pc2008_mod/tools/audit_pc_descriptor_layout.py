#!/usr/bin/env python3
"""Verify the original PC descriptor wire/runtime permutation against both archives."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import zlib

PINS = ('3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a',
        '6ff289280581ac91ad4db3e702197afb7e78f38fb1869e3a7adc52d19e692396',
        'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
        'c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd',
        '6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233')


def need(ok, message):
    if not ok: raise ValueError(message)


def sha(data): return hashlib.sha256(data).hexdigest()


def descriptors(index, arc, order, expected):
    need(struct.unpack_from(order+'I',index)[0]==52,'index header')
    offsets=struct.unpack_from(order+'53I',index,4)
    groups=[(b,c) for a,b,c in zip(offsets[::2],offsets[1::2],offsets[2::2])
            if index[a:b].split(b'\0')[0]==b'ShaderEffects']
    need(len(groups)==1,'effect group');b,c=groups[0]
    n,=struct.unpack_from(order+'I',index,b)
    need(n==expected and c-b==4+16*n,'effect count')
    ids=struct.unpack_from(order+f'{n}I',index,b+4)
    entries=[struct.unpack_from(order+'III',index,b+4+4*n+12*i) for i in range(n)]
    end,=struct.unpack_from('<I',arc);last=4
    for off,size,reserved in sorted(entries):
        need(not reserved and size>0 and last<=off<=end-size,'effect bounds');last=off+size
    need(last==end<=len(arc) and len(set(ids))==n,'effect archive extent')
    for key,(off,size,_) in sorted(zip(ids,entries)):
        raw=arc[off:off+size];pos=0
        def take(fmt):
            nonlocal pos
            width=struct.calcsize(order+fmt);need(width<=len(raw)-pos,'descriptor extent')
            values=struct.unpack_from(order+fmt,raw,pos);pos+=width;return values
        def name():
            nonlocal pos
            end=raw.find(b'\0',pos,min(pos+257,len(raw)));need(end>pos,'name extent')
            s=raw[pos:end];pos=end+1;return s
        need(zlib.crc32(name().upper())==key,'effect identity');h=take('6B4H')
        need(h[0]==h[1]==h[2]==h[5] and h[3]==3,'effect header')
        for _ in range(h[0]): name();take('IHH5B')
        for _ in range(h[1]+h[2]):
            name();n,=take('I');need(0<n<=len(raw)-pos,'program extent');pos+=n
        for count,fmt in ((h[7]+h[8],'II4B'),(h[9]+h[4],'2H'),(h[6],'4B')):
            for _ in range(count):take(fmt)
        result=[]
        for group in range(3):
            desc=take('IHH10B5H');n=desc[1]
            need(desc[0]==group and desc[2]%16==0,'group identity')
            names=take(f'{n}I');encoded=take(f'{n}I')
            need(len(set(names))==n,'name identity')
            wire=struct.pack('<IHH10B5H',*desc)+struct.pack(f'<{n}I',*names)+struct.pack(f'<{n}I',*encoded)
            result.append(wire)
        for _ in range(h[5]):
            count,n=take('2I');take(f'{n}I');take(f'{count*4}I')
        need(pos==len(raw),'unconsumed effect bytes')
        yield key,h[0],result


def runtime(wire): return wire[:16]+wire[20:28]+wire[16:20]+wire[28:]


def audit(raw):
    need(tuple(map(sha,raw))==PINS,'original input SHA256')
    # 005a369c's eight direct byte fields, two late byte fields, late u16,
    # then four earlier u16 fields: verify actual LEA instructions in order.
    exe=raw[4];base=0x401000;offset=0x200
    witnesses=((0x5a36c2,8),(0x5a36cc,9),(0x5a36d6,10),(0x5a36e0,11),
               (0x5a36ea,12),(0x5a36f7,13),(0x5a3701,14),(0x5a370b,15),
               (0x5a3715,24),(0x5a371f,25),(0x5a3729,26),(0x5a3733,16),
               (0x5a373d,18),(0x5a374a,20),(0x5a3754,22))
    for va,field in witnesses:
        p=va-base+offset;need(exe[p:p+3]==bytes((0x8d,0x46,field)),'native descriptor reader witness')
    need(exe[0x5a34de-base+offset:0x5a34de-base+offset+5]==bytes.fromhex('25ff030000'),'native slot mask witness')
    pc=list(descriptors(*raw[:2],'<',36));xb=list(descriptors(*raw[2:4],'>',233))
    global_schemas={g[0] for _,_,g in pc+xb};need(len(global_schemas)==1,'common global schema drift')
    global_wire=next(iter(global_schemas));need(sha(runtime(global_wire))=='c338f01348e89dbceb569f47382e3442d98579043c730e3234455e185dc06b2d','runtime global hash')
    mappings={sha(g[1]):sha(runtime(g[1])) for _,_,g in pc};need(len(mappings)==19 and sum(a!=b for a,b in mappings.items())==18,'PC material schema census')
    lights={g[2] for _,_,g in pc};need(len(lights)==1,'PC light schema census')
    light=next(iter(lights))
    fixtures=b''.join(struct.pack('<III',len(g[1]),p,k)+g[1] for k,p,g in pc if p)
    need(sum(bool(p) for _,p,_ in pc)==35,'material fixture count')
    return {'pc_effects':len(pc),'xbox_effects':len(xb),'common_global_schema':sha(global_wire),
            'runtime_global_schema':sha(runtime(global_wire)), 'pc_material_schemas':mappings,
            'pc_light_wire':light[:28].hex(),'pc_light_runtime':runtime(light)[:28].hex()}, fixtures


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('pc-index','pc-effects','xb-index','xb-effects','pc-exe'):p.add_argument('--'+n,type=Path,required=True)
    p.add_argument('--fixtures',type=Path);a=p.parse_args()
    report,fixtures=audit([getattr(a,n).read_bytes() for n in ('pc_index','pc_effects','xb_index','xb_effects','pc_exe')])
    if a.fixtures:
        with a.fixtures.open('xb') as f:f.write(fixtures)
    print(json.dumps(report,indent=2))
