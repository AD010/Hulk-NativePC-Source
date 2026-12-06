"""Recover counted texture parameter identity from original PC factories and
pinned group-1 descriptors. No mapping of the separate extra texture field.
Legacy material route only, not shader equivalence.
"""
import re
import struct
import zlib
from pc_breakable_diffuse_parameter_routes import (sha,require,PC_IMAGE_SHA,LOADER_SHA,WIR2_SHA)

PC_EFFECT_ARCHIVE_SHA='6ff289280581ac91ad4db3e702197afb7e78f38fb1869e3a7adc52d19e692396'
SCHEMAS=frozenset('''bf6e670081e5ae0ebf772b34cc8627b3e6b74624ac7f3cfb5bd8f4419844fcab
e8773eec93ec9d772969b19e5ea9e37c74429ccc9b626d65be70d35fa3dc66c0
73f3be3024d4c239fd5c5ec2fb8a6819b1807f82f54b4b3bd06ec46592a1c554
3b1698aa185f50b1e3c225e8d0053fd02be2a74c0e2bd5b62aca930f6a653dd4
15b5d6c70d27f6673a60f0a5af8d0a9c7a0daea7ae4693fd5d398521792414a6
c7799b755893699304f3a5fc44dda20924d9247a41e6a529baa708d71fd3998e
6f4c903c5e0674d44b13ff53768254973543fa589c6eab8d219d5d2a4359758f
57e3877379c8c10326b560f030f1e7af43843d1e4a794f926d4ab44db74a6c09
609667e407f5384c8c9ffead3fee635ebc644c24c1815538153a6e87bd2a025a
687cc8021741aee49a0d9ccfbf7605b6db501d6e8b35900d35416a537d9cba41
c862c73f63c71ae8a53eab7e3edf84e34af4a2a8b3992c3b5eeee4f936e45267
731bc7250388ff9e8c0fa6ec7a624f97399bd9b82285df076166f174be9cf108
73d03449697b6de3355e2b4781a6687e3bed2893bd722cc6de78e0a7cb573cbc
a9c851a8fe72a588913d14ae4b22b8454a1069ff89184c5293902b82cebc15df
895c607361d12436b3c82f8e233278f594d1de2ac032fd9534670a26f9bd5ce5
3b3d46a63c4c5dc386a08a2a4ce90cd177d51e01349395f37311ece0eea6e3db
f7de9871557816b0ecc6cbd35ce7bdbff72b4284d688bfcc7eae567a29ba3139
b258ce9bffa95e888639c77da53ee5c42f0ea788e48a34c1208395655b8a3996
323c9e679fd1d09f69061716e689bc8774ab34588d83227d6202874194151aff'''.split())

def native_schemas(image,archive,index):
    require(sha(image)==PC_IMAGE_SHA and sha(archive)==PC_EFFECT_ARCHIVE_SHA,'original PC inputs')
    require(sha(image[0x5d77fb-0x400e00:0x5d78dd-0x400e00])==LOADER_SHA,'counted texture loader')
    def string(va):
        require(0x7cc000<=va<0x84be00,'factory string address')
        at=va-0x400e00
        return image[at:image.index(0,at,at+128)]
    start=0x596d2d; code=image[start-0x400e00:0x59716a-0x400e00];result={}
    for m in re.finditer(rb'\x68(.{4})\x68(.{4})\x8b[\xc8-\xcf]\xe8(.{4})',code,re.S):
        a,c=struct.unpack('<II',m[1]+m[2]); target=start+m.end()+struct.unpack('<i',m[3])[0]
        # Only the common original factory; specialized constructors excluded.
        if target!=0x5c5eae:continue
        cls=string(c);effect=string(a)
        if not cls.startswith(b'ELastGen') or cls==b'ELastGenCollisionShader':continue
        key=zlib.crc32(effect.upper());o,n,z=index[key]
        require(z==0 and 4<=o<=len(archive)-n,'effect extent')
        raw=archive[o:o+n];require(raw.startswith(effect+b'\0'),'effect identity')
        hits=[]
        for match in re.finditer(b'(?=\x01\0\0\0)',raw):
            at=match.start()
            if at+28>len(raw):continue
            count,size=struct.unpack_from('<HH',raw,at+4)
            if not 0<count<=64 or size%16 or count>size//16 or at+28+count*8>len(raw):continue
            d=raw[at:at+28+count*8]
            if sha(d) not in SCHEMAS:continue
            first=struct.unpack_from('<H',d,22)[0];nt=d[12];names=struct.unpack_from('<%dI'%count,d,28);encoded=struct.unpack_from('<%dI'%count,d,28+4*count)
            if nt>2:continue
            fields=[]
            for i in range(nt):
                rows=[h for h,e in zip(names,encoded) if e>>16==0x2a and e&1023==first+i]
                require(len(rows)==1,'counted native parameter')
                fields.append(rows[0])
            require(len(set(fields))==len(fields),'duplicate native parameter')
            hits.append(tuple(fields))
        if len(hits)!=1:continue
        require(zlib.crc32(cls) not in result,'duplicate factory')
        result[zlib.crc32(cls)]=hits[0]
    return result

def source_schemas(wire):
    require(sha(wire)==WIR2_SHA and wire[:8]==b'HSM3WIR2' and struct.unpack_from('<II',wire,8)==(2,11622),'authored catalog')
    at=16;result={};count=0
    while at<len(wire):
        model,ordinal,cls,effect,key,slots,h0,h1,n,nt=struct.unpack_from('<10I',wire,at);at+=40
        require(model and cls and effect and ordinal<1024 and nt<=n<=slots<=512 and at+36*n<=len(wire),'source extent')
        fields=[struct.unpack_from('<9I',wire,at+36*j) for j in range(n)];at+=36*n
        tex=[f for f in fields if f[1]==1];require(len(tex)==nt and all(f[2]==1 and f[4]>>16==0x2a and f[5] for f in tex),'source texture fields')
        names=tuple(f[3] for f in tex);require(len(set(names))==len(names),'duplicate source name')
        require(result.setdefault(cls,names)==names,'source schema drift');count+=1
    require(at==len(wire) and count==11622 and len(result)==77,'source census')
    return result

def select_counted_route(source,native,source_names,native_names):
    a=source_names.get(source['class_id']);b=native_names.get(native['class_id'])
    if a is None or b is None or len(native['tail'])!=53 or struct.unpack_from('<I',native['tail'])[0]!=0:return None
    n=len(native['ids'])
    if not n or n>len(b) or len(a)!=len(source['ids']):return None
    if any(a.count(x)!=1 for x in b[:n]):return None
    route=tuple(a.index(x) for x in b[:n])
    if any(not source['ids'][i] or (p in source['ids'] and p!=source['ids'][i]) for p,i in zip(native['ids'],route)):return None
    return native['class_id'],route,None,native['tail'][4:]
