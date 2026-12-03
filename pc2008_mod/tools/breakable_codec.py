#!/usr/bin/env python3
"""Original EoR BruceBreakableData typed offline migration, not a runtime patch."""
import argparse
import collections
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import audit_pc_world_witnesses as e

PREFIX = b'&bruceclasslib_BruceBreakable'
SIZES = {'Data':60,'Stage':92,'Particle':20,'AlignedParticle':40,'Pickups':24,'BreakForce':24}
META = {'Data':0x9e3a10af,'Stage':0x6bf3f4d9,'Particle':0x52664003,'AlignedParticle':0xbd344f53,'Pickups':0x41ba2835,'BreakForce':0xbab06b49}
ARRAYS = {'Data':{52:'u32',56:'Stage'},'Stage':{76:'Particle',80:'AlignedParticle',84:'Pickups',88:'BreakForce'}}
REFS = {'Data':{44:'Skeletons',48:'HavokMopps'},'Stage':{44:'Models',48:'Havoks',64:'Sounds',68:'PclEffects',72:'Sounds'},'Particle':{4:'PclEffects'},'AlignedParticle':{4:'PclEffects'},'Pickups':{12:'Sounds',16:'PclEffects'}}
PINS = {
    '<': ('3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a','03a6f92ae18dbe27e84f5eccac4304489c42754fd5f44271e1306372a73c65aa','c45edfa83e775ce553307415eaa87b4fac487bf68ef35df8121c5f2422ba57dd'),
    '>': ('46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820','1a18692e8161783758382e61ef693821837ac0ce9dbe6ee5f82546cddd7343db','adb01255c60ee87bf9fb23a8018dd13a02b8cd368f0f652863844442be0f8ec7')}


def need(ok, msg):
    if not ok: raise ValueError(msg)


def sha(raw): return hashlib.sha256(raw).hexdigest()


def envelope(raw, order):
    need(len(raw)>=84 and order in PINS,'record extent/order')
    h=struct.unpack_from(order+'10I',raw)
    a,n=h[6:8]
    need(h[:2]==(72,72) and h[3]==(72+h[2]+3)&~3 and h[3]+h[4]==len(raw) and
         not any(raw[72+h[2]:h[3]]) and h[5]==h[8]==h[9]==0 and a%4==0 and n%8==0 and
         a+n<=h[2] and h[4]%4==0,'record envelope')
    d=raw[72:]; fixes={}
    for s,t in struct.iter_unpack(order+'II',d[a:a+n]):
        need(s%4==0 and s+4<=a and s not in fixes and a+n<=t<h[2],'class fixup bounds')
        fixes[s]=t
    def string(t):
        need(a+n<=t<h[2],'string extent')
        end=d.find(b'\0',t,h[2]);need(t<end,'string terminator')
        return d[t:end]
    return h,d,fixes,string


def schema(raw, order, cl):
    h,d,fix,string=envelope(raw,order)
    size=struct.unpack_from(order+'I',d)[0];need(size==SIZES[cl],'metadata class size')
    name,short,flag,s,zero,table,n=struct.unpack_from(order+'IIHHIII',d,size)
    need(string(name)==b'bruceclasslib::BruceBreakable'+cl.encode() and string(short)==b'BruceBreakable'+cl.encode() and
         (flag,s,zero,table)==(8,size,0,size+24) and table+16*n<=h[6],'metadata descriptor')
    fields=[]; covered=set()
    for i in range(n):
        pos=table+16*i
        p,off,arr,z=struct.unpack_from(order+'4I',d,pos)
        ty=string(fix[pos+12]);field=string(p)
        need(z==0 and off%4==0 and off>=4,'metadata member')
        if arr:
            need(off in ARRAYS.get(cl,{}) and ty==(b'&u32' if ARRAYS[cl][off]=='u32' else PREFIX+ARRAYS[cl][off].encode()),'metadata array type')
            width=4
        else:
            need(off not in ARRAYS.get(cl,{}) and ty in (b'&u32',b'&s32',b'&bool32',b'&float',b'&QDVec3'),'metadata scalar type')
            width=12 if ty==b'&QDVec3' else 4
        slots=set(range(off,off+width,4));need(off+width<=size and not slots&covered,'metadata field extent')
        covered|=slots;fields.append((off,field,ty,bool(arr)))
    need(covered==set(range(4,size,4)),'untyped metadata bytes')
    return tuple(fields)


def footer_relocations(words, expected):
    """Expand the native 0x580c34 relocation stream, without applying pointers.

    Low bits 0/2/3 encode one/two/three adjacent u32 lanes. Low bits 1
    encode a count in the upper bits followed by an aligned byte offset.
    The native loader adds the allocation base to each indicated lane.
    Require an exact, nonoverlapping match to the independently typed graph.
    """
    seen = set()
    i = 0
    while i < len(words):
        token = words[i]
        i += 1
        kind = token & 3
        if kind == 1:
            count = token >> 2
            need(i < len(words), 'truncated footer run')
            offset = words[i]
            i += 1
        else:
            count = kind or 1
            offset = token & ~3
        need(offset % 4 == 0 and 0 < count <= len(expected), 'invalid footer run')
        for lane in range(offset, offset + 4 * count, 4):
            need(lane in expected and lane not in seen, 'unexpected or repeated footer lane')
            seen.add(lane)
    need(seen == expected, 'missing footer relocation')
    return seen


def convert(raw, order, target, groups, schemas):
    need(target in PINS,'target order')
    h,d,fix,string=envelope(raw,order);a,n=h[6:8]
    if 0 not in fix or string(fix[0])!=PREFIX+b'Data':return None
    classes={}
    for s,t in fix.items():
        value=string(t);need(value.startswith(PREFIX),'foreign class')
        cl=value[len(PREFIX):].decode('ascii');need(cl in SIZES,'unknown class');classes[s]=cl
    starts=set();p=a+n
    while p<h[2]: starts.add(p);p+=len(string(p))+1
    need(p==h[2] and starts==set(fix.values()),'class string ownership')
    ranges=[]; seen=set(); pointers={}; refs=set(); counts=collections.Counter()
    def u(o):return struct.unpack_from(order+'I',d,o)[0]
    def reserve(o,n):
        need(o%4==0 and 0<=o<=a and 0<n<=a-o and all(o+n<=x or o>=y for x,y in ranges),'array extent/overlap')
        ranges.append((o,o+n))
    def reference(group,value):
        if value:
            need(value in groups[group],'missing '+group+' reference');refs.add((group,value))
    def obj(o,cl):
        need(classes.get(o)==cl and o not in seen and u(o)==0,'typed class ownership')
        seen.add(o);counts[cl]+=1
        for off,field,ty,arr in schemas[cl]:
            value=u(o+off)
            if off in REFS.get(cl,{}):reference(REFS[cl][off],value)
            if not arr or not value:continue
            child=ARRAYS[cl][off];sz=SIZES.get(child,4)
            need(4<=value<a,'array target');num=u(value-4);need(0<num<=10000,'array count')
            reserve(value-4,4+num*sz);pointers[o+off]=value
            for j in range(num):
                if child=='u32':reference('Animations',u(value+j*4))
                else:obj(value+j*sz,child)
    reserve(0,SIZES['Data']);obj(0,'Data');need(seen==set(classes),'unreachable class')
    covered=set(i for x,y in ranges for i in range(x,y))
    need(all(d[i]==0 for i in range(a) if i not in covered),'nonzero unowned bytes')
    footer=struct.unpack_from(order+str(h[4]//4)+'I',raw,h[3]);need(len(footer)>=3 and footer[:2]==(n+1,a),'footer prefix')
    footer_relocations(footer, set(range(a,a+n,4)) | set(pointers))
    out=bytearray(raw)
    for begin,end in ((0,40),(72,72+a+n),(h[3],len(raw))):
        for i in range(begin,end,4):struct.pack_into(target+'I',out,i,struct.unpack_from(order+'I',raw,i)[0])
    return bytes(out),refs,counts


def load(index,arc,meta,order):
    idx,raw,md=(p.read_bytes() for p in (index,arc,meta))
    need(tuple(map(sha,(idx,raw,md)))==PINS[order],'wrong original QuickData/index/metadata generation')
    g=e.groups(idx,order);e.checked_arc(raw,g['QuickDatas']);e.checked_arc(md,g['QDMetadatas'])
    return g,raw,{cl:schema(e.record(md,g['QDMetadatas'],key),order,cl) for cl,key in META.items()}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for label in ('pc','xbox'):
        for name in ('index','quickdatas','metadata'):p.add_argument('--'+label+'-'+name,type=Path,required=True)
    p.add_argument('--out',type=Path);a=p.parse_args()
    pc,pr,ps=load(a.pc_index,a.pc_quickdatas,a.pc_metadata,'<');xb,xr,xs=load(a.xbox_index,a.xbox_quickdatas,a.xbox_metadata,'>')
    need(ps==xs,'native metadata mismatch');report={}; candidates={};dependencies={}
    for label,g,raw,order,target in (('pc',pc,pr,'<','>'),('xbox',xb,xr,'>','<')):
        counts=collections.Counter();missing=collections.Counter();accepted=0
        for key in g['QuickDatas']:
            r=e.record(raw,g['QuickDatas'],key)
            # Select by bounded exact root-type fixup, not name substring.
            try:h,d,fix,string=envelope(r,order)
            except ValueError:continue
            if 0 not in fix or string(fix[0])!=PREFIX+b'Data':continue
            converted,refs,c=convert(r,order,target,g,ps)
            back,rr,cc=convert(converted,target,order,g,ps)
            need(back==r and rr==refs and cc==c,'roundtrip')
            accepted+=1;counts.update(c)
            if label=='xbox':
                missing.update(gr for gr,k in refs if k not in pc[gr]);candidates[key]=converted
                dependencies[f'{key:08x}']=[{'group':gr,'resource_hash':f'{k:08x}','original_pc_id_exists':k in pc[gr]} for gr,k in sorted(refs)]
        report[label]={'converted':accepted,'unsupported_footer':[],'classes':dict(counts),'dependencies_missing_from_pc':dict(missing)}
    need(report['pc']['converted']==246 and report['xbox']['converted']==818, 'original BreakableData corpus count drift')
    report.update(live_game_verified=False,installation_approved=False)
    if a.out:
        dest=a.out.resolve();repo=Path(__file__).resolve().parents[2]
        need(not dest.exists() and (repo==Path('/') or (dest!=repo and repo not in dest.parents)),
             'choose new private output outside source repository')
        dest.parent.mkdir(parents=True,exist_ok=True)
        with tempfile.TemporaryDirectory(prefix='.breakable-',dir=dest.parent) as folder:
            stage=Path(folder)/'complete';stage.mkdir()
            for key,data in candidates.items():(stage/f'{key:08x}.pc_candidate').write_bytes(data)
            (stage/'dependencies.json').write_text(json.dumps(dependencies,indent=2)+'\n')
            (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n');stage.rename(dest)
    print(json.dumps(report,indent=2))


if __name__=='__main__':main()
