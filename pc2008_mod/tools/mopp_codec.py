#!/usr/bin/env python3
"""Typed Havok 5.1 MOPP migration for the original five-class Hulk graph.
Offline candidate only; never loads a physics world or patches the executable.
"""
import argparse
import collections
import hashlib
import json
import struct
import tempfile
from pathlib import Path
import audit_pc_world_witnesses as evidence

EXE_SHA = '6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233'
INDEX_SHA = {'<':'3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a',
             '>':'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'}
ARC_SHA = {'<':'d83dfe00cdf38a2518afafc1d7029bfd3085bddf6739ebd17aea2e4a51c2523d',
           '>':'0ea4b1d6f9f97eac0f3f3558d8315460d14a34d2bbed01f04a9bd962f802920a'}
ROOTS = ('hkpRigidBody','hkpMoppBvTreeShape','hkpMoppCode','hkpStorageExtendedMeshShape',
         'hkpStorageExtendedMeshShapeMeshSubpartStorage')
MAGIC = bytes.fromhex('57e0e05710c0c010')
# hkClassMember type IDs from the pinned native x86 reflection tables.
LANES = {1:(1,1),2:(1,1),3:(1,1),4:(1,1),5:(2,1),6:(2,1),7:(4,1),8:(4,1),
         9:(8,1),10:(8,1),11:(4,1),12:(4,4),13:(4,4),18:(4,16),30:(4,1)}

def need(ok,msg):
    if not ok:raise ValueError(msg)

def sha(b):return hashlib.sha256(b).hexdigest()

class Reflection:
    def __init__(self,exe):
        need(sha(exe)==EXE_SHA,'wrong PC executable')
        self.exe=exe;self.classes={};self.names={}
        # Original hkClass constructor 0x667b90, direct static initialization.
        # Decode exact push-immediate arguments; no disassembler heuristics for
        # unknown executable builds. Verify the call target and class name.
        for i in range(0x200,0x3cb200-10):
            if exe[i]!=0xb9 or exe[i+5]!=0xe8:continue
            va=i-0x200+0x401000
            if va+10+struct.unpack_from('<i',exe,i+6)[0]!=0x667b90:continue
            args=[];j=i
            while len(args)<12:
                if exe[j-2]==0x6a:args.append(struct.unpack_from('<b',exe,j-1)[0]);j-=2
                elif exe[j-5]==0x68:args.append(struct.unpack_from('<I',exe,j-4)[0]);j-=5
                else:break
            if len(args)!=12:continue
            try:
                name=self.string(args[0])
                need(0<args[2]<=65536 and 0<=args[8]<=256,'class extent')
            except (ValueError,UnicodeError):continue
            cl,=struct.unpack_from('<I',exe,i+1)
            self.classes[cl]=(name,args[1],args[2],args[7],args[8])
            self.names[name]=cl
        need([self.classes[self.names[n]][2] for n in ROOTS]==[512,64,48,224,80],
             'original MOPP root class sizes')

    def raw(self,va,n):
        for base,off,length in ((0x401000,0x200,0x3cb000),(0x7cc000,0x3cb200,0x7fe00),
                                (0x84c000,0x44b000,0x21600)):
            if base<=va and n>=0 and va+n<=base+length:
                return self.exe[off+va-base:off+va-base+n]
        raise ValueError('reflection VA outside original image')

    def string(self,va):
        data=self.raw(va,128);end=data.find(b'\0')
        need(0<end<128,'reflection name')
        return data[:end].decode('ascii')

    def members(self,cl):
        name,parent,size,table,count=self.classes[cl]
        if parent:yield from self.members(parent)
        for i in range(count):
            ptr,sub,enum,t,st,count,flags,offset,attr=struct.unpack('<IIIBBHHHI',self.raw(table+24*i,24))
            yield self.string(ptr),sub,t,st,count,flags,offset

    def size(self,cl,t,st):
        if t==24:return self.size(0,st,0)
        if t in LANES:return LANES[t][0]*LANES[t][1]
        if t in (20,29):return 4
        if t==25:return self.classes[cl][2]
        if t==22:return 12
        if t==26:return 8
        raise ValueError('unsupported reflected type '+str(t))

class TypedData:
    def __init__(self,data,endian,target,reflection,local,global_,roots):
        self.data=data;self.out=bytearray(data);self.e=endian;self.t=target;self.r=reflection
        self.local=local;self.global_=global_;self.used=set();self.ranges=[];self.lanes=set();self.arrays={}
        for offset,cl in roots:self.reserve(offset,reflection.classes[cl][2])
        for offset,cl in roots:self.object(offset,cl)
        need(self.used==set(local)|set(global_),'unconsumed relocation')

    def reserve(self,at,size):
        need(0<=at and 0<size and at+size<=len(self.data),'typed object extent')
        need(all(at+size<=a or at>=b for a,b in self.ranges),'overlapping typed data')
        self.ranges.append((at,at+size))

    def lane(self,at,width):
        need(0<=at and at+width<=len(self.data),'typed scalar extent')
        need(not any(i in self.lanes for i in range(at,at+width)),'overlapping reflected scalar')
        self.lanes.update(range(at,at+width))
        if self.e!=self.t:self.out[at:at+width]=self.data[at:at+width][::-1]

    def u32(self,at):return struct.unpack_from(self.e+'I',self.data,at)[0]

    def pointer(self,at):
        need(self.u32(at)==0,'nonzero serialized pointer')
        self.lane(at,4)
        if at in self.local or at in self.global_:self.used.add(at)

    def object(self,at,cl):
        size=self.r.classes[cl][2]
        for name,sub,t,st,count,flags,off in self.r.members(cl):
            # 0x400 is the original SERIALIZE_IGNORED flag. Do not read
            # ignored runtime cache fields as serialized graph references.
            if flags&0x400:continue
            unit=self.r.size(sub,t,st)
            need(off+unit*(count or 1)<=size,'reflected member exceeds object')
            for j in range(count or 1):self.value(at+off+j*unit,sub,t,st,name)

    def value(self,at,cl,t,st,name):
        if t==24:return self.value(at,0,st,0,name)
        if t in LANES:
            width,n=LANES[t]
            for i in range(n):self.lane(at+i*width,width)
        elif t in (20,29):self.pointer(at)
        elif t==25:self.object(at,cl)
        elif t in (22,26):
            self.pointer(at);n=self.u32(at+4);self.lane(at+4,4)
            if t==22:
                cap=self.u32(at+8)&0x3fffffff;self.lane(at+8,4)
                need(n<=cap,'array capacity')
            need(n<=4_000_000,'array count')
            if not n:
                need(at not in self.local and at not in self.global_,'empty array fixup');return
            need(at in self.local and at not in self.global_,'missing local array fixup')
            target=self.local[at];unit=self.r.size(cl,st,0)
            self.reserve(target,n*unit)
            self.arrays[name]=(n,target,unit)
            # Preserve uint8 arrays (including MOPP VM instructions) exactly.
            # They are not arrays of endian-sensitive 32-bit words.
            if st in (1,2,3,4):return
            for i in range(n):self.value(target+i*unit,cl,st,0,name)
        else:raise ValueError('unsupported reflected member')


def convert(raw,key,endian,target,reflection,reference_names=None):
    need(endian in ('<','>') and target in ('<','>'),'byte order')
    mark=raw.find(MAGIC,0,256);need(mark>5,'Havok envelope')
    name=raw[:mark-4];need(name[-1:]==b'\0' and evidence.crc(name[:-1])==key,'resource name')
    z=raw[mark:];need(struct.unpack_from(endian+'I',raw,mark-4)[0]==len(z),'packfile extent')
    layout=b'\x04\x01\x00\x01' if endian=='<' else b'\x04\x00\x00\x01'
    need(z[16:20]==layout and z[40:64]==b'Havok-5.1.0-r1\0'+b'\xff'*9,'layout/version')
    need(struct.unpack_from(endian+'II',z,8)==(key,5),'packfile key/version')
    need(struct.unpack_from(endian+'5I',z,20)==(3,1,0,0,446),'packfile root')
    sections=[]
    for i,tag in enumerate((b'__classnames__',b'__data__',b'__types__')):
        p=64+48*i;need(z[p:p+20]==tag.ljust(19,b'\0')+b'\xff','section tag')
        sections.append(struct.unpack_from(endian+'7I',z,p+20))
    cs,cl,*rest=sections[0];base,loc,glob,virt,exp,imp,end=sections[1]
    need(cs==208 and cl==1136 and rest==[cl]*5 and base==cs+cl and
         (glob-loc,virt-glob,exp-virt)==(64,48,64) and exp==imp==end and
         sections[2]==(base+end,0,0,0,0,0,0) and base+end==len(z),'section extent')
    out=bytearray(z)
    def put(at,v):struct.pack_into(target+'I',out,at,v)
    for at in (8,12,20,24,28,32,36):put(at,struct.unpack_from(endian+'I',z,at)[0])
    out[17]=int(target=='<')
    for i,section in enumerate(sections):struct.pack_into(target+'7I',out,84+48*i,*section)
    names={};p=cs
    while p+4<=base and z[p:p+4]!=b'\xff'*4:
        need(z[p+4]==9,'class name marker')
        stop=z.index(0,p+5,base);n=z[p+5:stop].decode('ascii');sig=struct.unpack_from(endian+'I',z,p)[0]
        names[p+5-cs]=(n,sig);put(p,sig);p=stop+1
    need(len(names)==45 and z[p:base]==b'\xff'*(base-p),'class name table')
    if reference_names is not None:need(names==reference_names,'class signature table differs from PC')
    d=z[base:base+loc];local={};global_={};roots=[]
    for begin,finish,width in ((loc,glob,2),(glob,virt,3),(virt,exp,3)):
        pos=begin
        while pos+4*width<=finish:
            row=struct.unpack_from(endian+str(width)+'I',z,base+pos)
            struct.pack_into(target+str(width)+'I',out,base+pos,*row);pos+=width*4
            if row[0]==0xffffffff:
                need(all(v==0xffffffff for v in row),'fixup sentinel');continue
            need(row[0]+4<=loc,'fixup source')
            if begin==loc:
                need(row[1]<loc and row[0] not in local,'local fixup');local[row[0]]=row[1]
            elif begin==glob:
                need(row[1]==1 and row[2]<loc and row[0] not in global_,'global fixup');global_[row[0]]=row[2]
            else:
                need(row[1]==0 and row[2] in names,'virtual class');roots.append((row[0],names[row[2]][0]))
        need(z[base+pos:base+finish]==b'\xff'*(finish-pos),'fixup padding')
    need(tuple(n for _,n in roots)==ROOTS and len(local)==7 and len(global_)==4 and
         not set(local)&set(global_),'unsupported MOPP graph')
    o=[at for at,_ in roots];need(o[:3]==[0,512,576] and o[4]-o[3]==304,'root layout')
    need(global_=={0x10:0x200,0x210:0x240,0x234:o[3],o[3]+288:o[4]},'MOPP global target graph')
    need(local.get(0x260)==0x270 and local.get(o[3]+0x50)==o[3]+224 and
         local.get(o[3]+0xc0)==o[3]+288,'MOPP local target graph')
    typed=TypedData(d,endian,target,reflection,local,global_,[(at,reflection.names[n]) for at,n in roots])
    out[base:base+loc]=typed.out
    a=typed.arrays;need(set(a)=={'data','trianglesSubparts','meshstorage','vertices','indices32','materialIndices','materials'},'array graph')
    nv,ni,nmi,nmat=(a[n][0] for n in ('vertices','indices32','materialIndices','materials'))
    need(ni==4*nmi and nv>0 and nmat>0,'mesh array relationship')
    indices=struct.unpack_from(endian+str(ni)+'I',d,a['indices32'][1]);need(all(v<nv for i,v in enumerate(indices) if i%4!=3),'vertex index')
    need(all(v<nmat for v in d[a['materialIndices'][1]:a['materialIndices'][1]+nmi]),'material index')
    count,at,_=a['data'];need(typed.out[at:at+count]==d[at:at+count],'MOPP instruction bytes changed')
    need(o[3]==(at+count+15)&~15,'MOPP instruction extent')
    # The fourth index word is preserved, not interpreted as a vertex index.
    return name+struct.pack(target+'I',len(out))+out,names,{'vertices':nv,'triangles':nmi,'mopp_bytes':a['data'][0]}


def load(index,arc,endian):
    idx=index.read_bytes();data=arc.read_bytes()
    need(sha(idx)==INDEX_SHA[endian] and sha(data)==ARC_SHA[endian],'wrong original HavokMopps generation')
    rows=evidence.groups(idx,endian)['HavokMopps'];evidence.checked_arc(data,rows)
    return rows,data


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','pc-index','pc-mopps','xbox-index','xbox-mopps'):p.add_argument('--'+n,type=Path,required=True)
    p.add_argument('--out',type=Path,help='private offline PC candidate packfiles, NOT an installable sidecar')
    args=p.parse_args();r=Reflection(args.exe.read_bytes());names=None;report={}
    if args.out is not None:
        destination=args.out.resolve();repo=Path(__file__).resolve().parents[2]
        need(not destination.exists() and (repo==Path('/') or (destination!=repo and repo not in destination.parents)),
             'choose new private output outside source repository')
    candidates={}
    for endian,idx,arc in (('<',args.pc_index,args.pc_mopps),('>',args.xbox_index,args.xbox_mopps)):
        rows,data=load(idx,arc,endian);counts=collections.Counter();other='>' if endian=='<' else '<'
        for key in rows:
            raw=evidence.record(data,rows,key);out,n,info=convert(raw,key,endian,other,r,names)
            if names is None:names=n
            back,_,_=convert(out,key,other,endian,r,names)
            need(back==raw,'typed conversion roundtrip')
            counts.update(info)
            if endian=='>' and args.out is not None:candidates[key]=out
        report['pc' if endian=='<' else 'xbox']={'records':len(rows),**counts}
    report.update(live_game_verified=False,installation_approved=False)
    if args.out is not None:
        destination.parent.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='.mopp-candidate-',dir=destination.parent) as folder:
            stage=Path(folder)/'complete';stage.mkdir()
            for key,data in candidates.items():(stage/f'{key:08x}.pc_candidate').write_bytes(data)
            (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
            need(not destination.exists(),'output already exists')
            stage.rename(destination)
    print(json.dumps(report,indent=2))

if __name__=='__main__':main()
