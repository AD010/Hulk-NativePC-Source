#!/usr/bin/env python3
"""Convert the original Hulk HAVOKS.ARC corpus using pinned native reflection.

Separate from HAVOKMOP.ARC. Offline candidates, not an installed physics world.
Only the authenticated original inputs may be batch converted. No game bytes
are embedded in this tool or its reports.
"""
import argparse
import collections
import json
import struct
import tempfile
from pathlib import Path

import audit_pc_world_witnesses as evidence
import mopp_codec as mopp

ARC_SHA = {'<': '3ce309eb6bdc81c05b6133497af0ffeaa62c5ba7a94e3405d4195202cb60a224',
           '>': '56311212d509fd2b38366f6aa5756e4efeb081015dff898212d04cce3677fca8'}
ROOTS = frozenset(('hkpPhysicsData', 'hkpPhysicsSystem', 'hkpRigidBody', 'hkpBoxShape',
    'hkpConvexTranslateShape', 'hkpConvexVerticesShape', 'hkpConstraintInstance',
    'hkpLimitedHingeConstraintData', 'hkpRagdollConstraintData', 'hkpCapsuleShape',
    'hkpCylinderShape', 'hkpSphereShape', 'hkpConvexTransformShape',
    'hkpMoppBvTreeShape', 'hkpMoppCode', 'hkpSimpleMeshShape'))
need = mopp.need


class Reflection(mopp.Reflection):
    def size(self, cl, t, st):
        # hkMatrix3 is three 16-byte vectors. The original ragdoll motor
        # atom contains this field at +16, followed by motors[3] at +64.
        if t == 14:
            return 48
        return super().size(cl, t, st)

    def derives(self, actual, expected):
        while actual:
            if actual == expected:
                return True
            actual = self.classes[actual][1]
        return False


class TypedData(mopp.TypedData):
    def __init__(self, data, endian, target, reflection, local, global_, roots):
        self.roots = dict(roots)
        need(len(self.roots) == len(roots), 'duplicate virtual object')
        self.object_edges = []
        self.owner = None
        self.string_targets = set()
        super().__init__(data, endian, target, reflection, local, global_, roots)
        # Require every relocation to land at an object or exactly the
        # array/string payload described by its owning reflected field.
        graph = collections.defaultdict(set)
        for owner, src, dst, expected in self.object_edges:
            need(dst in self.roots and expected and
                 reflection.derives(self.roots[dst], expected), 'incompatible object relocation target')
            need(owner in self.roots, 'missing owning object')
            graph[owner].add(dst)
        reached = set()
        todo = [0]
        while todo:
            root = todo.pop()
            if root in reached:
                continue
            reached.add(root)
            todo.extend(graph[root]-reached)
        need(reached == set(self.roots), 'unreachable virtual object')

    def object(self, at, cl):
        outer = self.owner
        if outer is None:
            need(self.roots.get(at) == cl, 'unexpected root owner')
            self.owner = at
        try:
            super().object(at, cl)
        finally:
            self.owner = outer

    def value(self, at, cl, t, st, name):
        if t == 14:
            for i in range(12):
                self.lane(at+4*i, 4)
        elif t == 20:
            self.pointer(at)
            need(at not in self.local, 'object pointer with local relocation')
            if at in self.global_:
                self.object_edges.append((self.owner, at, self.global_[at], cl))
        elif t == 29:
            self.pointer(at)
            need(at not in self.global_, 'string with global relocation')
            if at in self.local:
                dest = self.local[at]
                stop = self.data.find(b'\0', dest)
                need(dest < stop < len(self.data) and stop-dest <= 1024 and
                     all(32 <= b < 127 for b in self.data[dest:stop]), 'invalid serialized string')
                if dest not in self.string_targets:
                    self.reserve(dest, stop-dest+1)
                    self.string_targets.add(dest)
        else:
            super().value(at, cl, t, st, name)


def convert(raw, key, endian, target, reflection, signatures=None):
    need(endian in ('<','>') and target in ('<','>'), 'byte order')
    mark = raw.find(mopp.MAGIC, 0, 256)
    need(mark > 11 and raw[:6] == b'\0'*6 and raw[mark-1] == 1, 'Havok resource envelope')
    name = raw[6:mark-5]
    need(name[-1:] == b'\0' and evidence.crc(name[:-1]) == key, 'Havok resource name')
    z = raw[mark:]
    need(208 <= len(z) <= 4<<20 and struct.unpack_from(endian+'I',raw,mark-5)[0] == len(z), 'packfile size')
    need(z[16:20] == (b'\x04\x01\x00\x01' if endian == '<' else b'\x04\x00\x00\x01') and
         z[40:64] == b'Havok-5.1.0-r1\0'+b'\xff'*9, 'layout/version')
    need(struct.unpack_from(endian+'II',z,8) == (key,5), 'packfile tag/version')
    count,root_section,root_offset,name_section,name_offset = struct.unpack_from(endian+'5I',z,20)
    need((count,root_section,root_offset,name_section) == (3,1,0,0), 'unsupported root')
    sections=[]
    for i,tag in enumerate((b'__classnames__',b'__data__',b'__types__')):
        p=64+48*i
        need(z[p:p+20] == tag.ljust(19,b'\0')+b'\xff','section tag')
        sections.append(struct.unpack_from(endian+'7I',z,p+20))
    cs,cl,*rest=sections[0]; base,loc,glob,virt,exp,imp,end=sections[1]
    need(cs==208 and cl>0 and rest==[cl]*5 and base==cs+cl and
         0<loc<=glob<=virt<=exp==imp==end and sections[2]==(base+end,0,0,0,0,0,0)
         and base+end==len(z), 'section extent')
    out=bytearray(z)
    def put(at,v):struct.pack_into(target+'I',out,at,v)
    for at in (8,12,20,24,28,32,36):put(at,struct.unpack_from(endian+'I',z,at)[0])
    out[17]=int(target=='<')
    for i,section in enumerate(sections):struct.pack_into(target+'7I',out,84+48*i,*section)
    names={}; byname={}; p=cs
    while p+4<=base and z[p:p+4]!=b'\xff'*4:
        need(p+5<base and z[p+4]==9,'class marker')
        stop=z.index(0,p+5,base);n=z[p+5:stop].decode('ascii');sig=struct.unpack_from(endian+'I',z,p)[0]
        need(n and n not in byname,'duplicate class name')
        names[p+5-cs]=n;byname[n]=sig;put(p,sig);p=stop+1
    need(z[p:base]==b'\xff'*(base-p) and names.get(name_offset)=='hkpPhysicsData','class table/root')
    if signatures is not None:
        need(all(signatures.get(n)==sig for n,sig in byname.items()),'unknown or changed PC class signature')
    d=z[base:base+loc];local={};global_={};roots=[]
    for begin,finish,width,kind in ((loc,glob,2,'local'),(glob,virt,3,'global'),(virt,exp,3,'virtual')):
        pos=begin
        while pos+4*width<=finish:
            row=struct.unpack_from(endian+str(width)+'I',z,base+pos)
            struct.pack_into(target+str(width)+'I',out,base+pos,*row);pos+=width*4
            if row[0]==0xffffffff:
                need(all(v==0xffffffff for v in row),'fixup sentinel');continue
            need(row[0]+4<=loc,'fixup source')
            if kind=='local':
                need(row[1]<loc and row[0] not in local,'local fixup');local[row[0]]=row[1]
            elif kind=='global':
                need(row[1]==1 and row[2]<loc and row[0] not in global_,'global fixup');global_[row[0]]=row[2]
            else:
                need(row[1]==0 and row[2] in names and names[row[2]] in ROOTS,'virtual class')
                roots.append((row[0],names[row[2]]))
        need(z[base+pos:base+finish]==b'\xff'*(finish-pos),'fixup padding')
    need(roots and roots[0]==(0,'hkpPhysicsData') and len(roots)>1 and
         not set(local)&set(global_),'physics object graph')
    typed=TypedData(d,endian,target,reflection,local,global_,[(at,reflection.names[n]) for at,n in roots])
    out[base:base+loc]=typed.out
    return raw[:mark-5]+struct.pack(target+'I',len(out))+b'\x01'+out,byname,collections.Counter(n for _,n in roots)


def load(index,arc,endian):
    idx=index.read_bytes();data=arc.read_bytes()
    need(mopp.sha(idx)==mopp.INDEX_SHA[endian] and mopp.sha(data)==ARC_SHA[endian],'wrong original Havoks generation')
    rows=evidence.groups(idx,endian)['Havoks'];evidence.checked_arc(data,rows)
    return rows,data


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('exe','pc-index','pc-havoks','xbox-index','xbox-havoks'):
        p.add_argument('--'+n,type=Path,required=True)
    p.add_argument('--out',type=Path,help='private offline candidates, not an installable sidecar')
    a=p.parse_args();r=Reflection(a.exe.read_bytes());signatures={};report={};candidates={};original_pc={};shared=exact=0
    if a.out is not None:
        destination=a.out.resolve();repo=Path(__file__).resolve().parents[2]
        need(not destination.exists() and (repo==Path('/') or (destination!=repo and repo not in destination.parents)),
             'choose new private output outside source repository')
    for endian,idx,arc in (('<',a.pc_index,a.pc_havoks),('>',a.xbox_index,a.xbox_havoks)):
        rows,data=load(idx,arc,endian);other='>' if endian=='<' else '<';counts=collections.Counter()
        for key in rows:
            raw=evidence.record(data,rows,key)
            try:
                out,n,info=convert(raw,key,endian,other,r,signatures if endian=='>' else None)
                back,_,_=convert(out,key,other,endian,r,n)
                need(back==raw,'typed conversion roundtrip')
            except (ValueError,KeyError,struct.error) as exc:
                raise ValueError(f'{endian} {key:08x}: {exc}') from exc
            for name,sig in n.items():
                need(signatures.get(name,sig)==sig,'inconsistent class signature corpus')
                signatures[name]=sig
            counts.update(info)
            if endian=='<':original_pc[key]=raw
            elif key in original_pc:
                shared+=1
                exact+=out==original_pc[key]
            if endian=='>' and a.out is not None:candidates[key]=out
        report['pc' if endian=='<' else 'xbox']={'records':len(rows),'virtual_classes':dict(counts)}
    report.update(class_signatures=len(signatures),shared_ids=shared,exact_native_pc_matches=exact,
                  live_game_verified=False,installation_approved=False)
    if a.out is not None:
        destination.parent.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='.havoks-candidate-',dir=destination.parent) as folder:
            stage=Path(folder)/'complete';stage.mkdir()
            for key,data in candidates.items():(stage/f'{key:08x}.pc_candidate').write_bytes(data)
            (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
            need(not destination.exists(),'output already exists');stage.rename(destination)
    print(json.dumps(report,indent=2))

if __name__=='__main__':main()
