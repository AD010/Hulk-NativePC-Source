"""Verified legacy LowOpaque projection for original specular-only materials.

All Xbox fields remain available in HSM3WIR2. This is NOT Xbox shading parity.
Only original same-name native/source observations with a unique native
material route qualify; unknown or consumed numeric fields are never dropped.
"""
from collections import defaultdict
import math
import struct
import zlib
from pc_breakable_diffuse_parameter_routes import authenticate_pc,require,sha,WIR2_SHA,RIGID
from pc_breakable_collision_split_header import authenticate_split_reader
from pc_breakable_counted_texture_routes import select_counted_route

SPECULAR=((b'SpecularColor',3),(b'SpecularExponent',1),(b'SpecularLevel',1))
TEX=(b'DiffuseMap',b'NormalMap',b'LightMap',b'LightDirMap')
EFFECTS={
 0x4d82b383:(0x37363679,'da9127548c44420ab9d7ce4e57f475e68f98a695e1c0e1b8ce67d1389499f303',SPECULAR,TEX),
 0x09c92d4f:(0xd184ee6e,'00b0ceac1b67a50feb358de6fb496e40a58622f636ed837bace555f561bc03e7',SPECULAR,(TEX[0],b'SpecularMap',*TEX[1:])),
 0x2d7fc44c:(0xdfd34f61,'3768274b860f67a389e9c6d868775e14e166133f7b9d5b7c0e806aab1482cdff',SPECULAR[1:],TEX),
 0x106e9398:(0x6e0548c0,'4bb73f17884f52464716a4421b4af5fccfb3c2b2ec456ade51c424523e477ff8',(*SPECULAR[1:],(b'SpecularDensity',1)),(TEX[0],b'GlossMap',*TEX[1:])),
 0x9723022f:(0x18c25b67,'fa4a15b8ee48f35c6de01d9d837d3b782691f94d85da3ee6469809a66825813d',SPECULAR[1:],(TEX[0],TEX[1],b'SpecularMap',*TEX[2:])),
 0x82abb07:(0x6afec8b0,'5402c6ecc46bed489f2760dd04d135625dd8d03cec3be6b1e35ab4e72a3a0c37',SPECULAR[1:],TEX),
 0x548f556:(0xfbca0e3d,'75c4d7bfd048521bb44290d08dda097c1c01a5936056b26fafc244a401f25ced',(*SPECULAR[1:],(b'EnvironmentLevel',1)),(*TEX[:2],b'EnvironmentMap',*TEX[2:])),
}

def cstring(raw,at):
    require(0<=at<len(raw),'name offset')
    end=raw.find(b'\0',at,min(at+256,len(raw)))
    require(end>at,'name extent')
    return raw[at:end],end+1

def programs(raw,e,key):
    name,at=cstring(raw,0);require(zlib.crc32(name.upper())==key,'effect identity')
    h=struct.unpack_from(e+'6B4H',raw,at);at+=14
    require(h[0]==h[1]==h[2]==h[5] and h[3]==3,'effect counts')
    for i in range(h[0]):
        label,at=cstring(raw,at);row=struct.unpack_from(e+'IHH5B',raw,at);at+=13
        require(row[0]==zlib.crc32(label) and row[3:6]==(i,i,i),'technique identity')
    for i in range(2*h[0]):
        _,at=cstring(raw,at);n,=struct.unpack_from(e+'I',raw,at);at+=4
        require(0<n<=len(raw)-at,'program extent')
        yield i<h[0],raw[at:at+n]
        at+=n

def ctab(program,vertex,e):
    if e=='>':
        flags,virtual,physical,_,ct,*_=struct.unpack_from('>9I',program)
        require(flags==(0x102a1101 if vertex else 0x102a1100) and virtual+physical==len(program) and 36<=ct<=virtual-4,'source envelope')
        n,=struct.unpack_from('>I',program,ct);require(28<=n<=virtual-ct-4,'source CTAB extent')
        table=program[ct+4:ct+4+n]
    else:
        version,token=struct.unpack_from('<II',program)
        require(version==(0xfffe0200 if vertex else 0xffff0200) and token&65535==0xfffe and program[8:12]==b'CTAB','native CTAB header')
        n=(token>>16)*4-4;require(28<=n<=len(program)-12,'native CTAB extent');table=program[12:12+n]
    size,_,version,count,off,_,_=struct.unpack_from(e+'7I',table)
    expected=(0xfffe0300 if vertex else 0xffff0300) if e=='>' else (0xfffe0200 if vertex else 0xffff0200)
    require(size==28 and version==expected,'CTAB version')
    require(count<=256 and (not count and not off or 28<=off<=len(table)-20*count),'CTAB rows')
    result={}
    for i in range(count):
        name_at,rs,reg,n,res,ty,default=struct.unpack_from(e+'I4H2I',table,off+20*i)
        require(28<=name_at<len(table) and 28<=ty<=len(table)-16 and (e=='<' or not res) and rs<4 and n>0,'CTAB field')
        name,_=cstring(table,name_at);require(name not in result,'duplicate name')
        cls,typ,rows,cols,elems,members,ma=struct.unpack_from(e+'6HI',table,ty)
        require(not members and not ma and 1<=rows<=4 and 1<=cols<=4 and elems>0,'CTAB shape')
        result[name]=(rs,rows,cols,elems)
    return result

class SpecularProjection:
    def __init__(self,image,pc_effect,source_effects,wire):
        require(authenticate_pc(image,pc_effect) and authenticate_split_reader(image),'native material reader')
        require(sha(wire)==WIR2_SHA and wire[:16]==b'HSM3WIR2'+struct.pack('<II',2,11622),'source material catalog')
        native_names=set(struct.unpack_from('<7I',pc_effect,3827+28));native_ctab=set()
        for v,p in programs(pc_effect,'<',0x81d1f366):native_ctab.update(ctab(p,v,'<'))
        require(all(zlib.crc32(n) not in native_names and n not in native_ctab for _,_,numeric,_ in EFFECTS.values() for n,_ in numeric),'source specular is consumed by native')
        self.rows={};self.shapes={};self.observations=defaultdict(list)
        for cls,(eid,pin,numeric,textures) in EFFECTS.items():
            raw=source_effects[eid];require(sha(raw)==pin,'source effect identity')
            seen=defaultdict(set)
            for v,p in programs(raw,'>',eid):
                for n,shape in ctab(p,v,'>').items():seen[n].add(shape)
            for n,w in numeric:require(seen[n]=={(2,1,w,1)},'source specular CTAB shape')
            for n in textures:require(seen[n] and all(s[0]==3 for s in seen[n]),'source texture CTAB shape')
            self.shapes[cls]=(tuple(zlib.crc32(n) for n,_ in numeric),tuple(zlib.crc32(n) for n in textures))
        at=16
        while at<len(wire):
            model,ordinal,cls,eid,key,slots,h0,h1,n,nt=struct.unpack_from('<10I',wire,at);at+=40
            require(nt<=n<=slots<=512 and at+36*n<=len(wire),'source material extent')
            fields=[struct.unpack_from('<9I',wire,at+i*36) for i in range(n)];at+=36*n
            if cls not in EFFECTS:continue
            expected,_,numeric,textures=EFFECTS[cls]
            require(eid==expected and len(fields)==len(numeric)+len(textures) and h1==len(fields),'source effect descriptor')
            ns=[f for f in fields if f[1]==0];ts=[f for f in fields if f[1]==1]
            require(tuple((f[3],f[2]) for f in ns)==tuple((zlib.crc32(n),w) for n,w in numeric) and tuple(f[3] for f in ts)==self.shapes[cls][1],'source field names')
            bits=tuple(v for f in ns for v in f[5:5+f[2]])
            require(all(math.isfinite(struct.unpack('<f',struct.pack('<I',b))[0]) for b in bits),'source numeric finite')
            require((model,ordinal) not in self.rows,'source row duplicate')
            self.rows[model,ordinal]=(cls,key,struct.pack('>3I',h0,h1,nt)+struct.pack('>%dI'%nt,*(f[5] for f in ts))+struct.pack('>%dI'%len(bits),*bits))
        require(at==len(wire) and all(any(v[0]==cls for v in self.rows.values()) for cls in EFFECTS),'source material census')

    def verify(self,model,ordinal,a):
        if a['class_id'] not in EFFECTS:return False
        require(self.rows.get((model,ordinal))==(a['class_id'],a['w'][9],a['body']),'source exact material body')
        return True

    @staticmethod
    def keys(a,role):
        if a['class_id'] not in EFFECTS or not role:return ()
        common=(a['class_id'],a['body'][:8],len(a['ids']),role)
        w=a['w'];header=w[:3]+w[4:8]
        return ((62,common,header,a['name'].lower()),(63,common,header),(60,common,a['name'].lower()),(61,common))

    def observe(self,model,ordinal,a,b,ar,br,source_names,native_names):
        if a['name'].lower()!=b['name'].lower() or not self.verify(model,ordinal,a) or not ar:return
        # All eligible original pair observations participate, including failures.
        route=select_counted_route(a,b,source_names,native_names)
        if (not br or route is None or route[0]!=RIGID or route[2] is not None):route=None
        for key in self.keys(a,ar):self.observations[key].append((model,route,a['tail']))

    def select(self,model,ordinal,a,role):
        if not self.verify(model,ordinal,a):return None
        for key in self.keys(a,role):
            rows=self.observations.get(key,());routes={r for _,r,_ in rows};ids={m for m,_,_ in rows};values={v for _,_,v in rows}
            if len(routes)==1 and None not in routes and len(ids)>=3 and len(values)>=2:
                return (key[0],),next(iter(routes)),ids
        return None
