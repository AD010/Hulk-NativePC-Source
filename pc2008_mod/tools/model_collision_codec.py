#!/usr/bin/env python3
"""Retail EColOctree and its attached collision geometry, PC/Xbox endian codec.

Native PC witnesses: EColOctree registration 0x5e532c, reader 0x5e3b1a,
primitive size 0x5e3164, index expansion 0x5e2e9e, u16 child read 0x5e4042.
The compressed primitive stream has a platform-independent byte order. Do
not swap it. Range metadata and the final model word stay opaque scalars.
Only the observed simple prefix and empty final object qualify as a whole
footer. All other footers retain unconverted prefix/suffix data.
"""
import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import struct
import tempfile

import audit_pc_world_witnesses as evidence
from audit_model_material_layout import PINS, need, surfaces
from model_mesh_groups import read

KEYS=('pc_index','pc_models','pc_exe','xb_index','xb_models')
HEADER=(1,1,0xf76b628f,0,0,0x8f3d3b32,0,1)
HEADER_FMT='3IHIIHI'
TRAILER=(0x5abad902,1,0,0)


def sha(data):return hashlib.sha256(data).hexdigest()


class Reader:
    def __init__(self,raw,order,target,at):
        need(order in ('<','>') and target in ('<','>') and 0<=at<=len(raw),'collision reader extent/order')
        self.raw=raw;self.order=order;self.target=target;self.at=at;self.out=bytearray()

    def bytes(self,n):
        need(0<=n<=len(self.raw)-self.at,'collision field extent')
        value=self.raw[self.at:self.at+n];self.at+=n;return value

    def take(self,fmt):
        value=struct.unpack(self.order+fmt,self.bytes(struct.calcsize(self.order+fmt)))
        self.out.extend(struct.pack(self.target+fmt,*value));return value

    def array(self,fmt):
        count,=self.take('I');width=struct.calcsize(self.order+fmt)
        need(count<=(len(self.raw)-self.at)//width,'collision array extent')
        raw=self.bytes(count*width)
        values=list(struct.iter_unpack(self.order+fmt,raw))
        if self.order==self.target:self.out.extend(raw)
        else:
            for value in values:self.out.extend(struct.pack(self.target+fmt,*value))
        return values

    def floats(self,fmt):
        values=self.take(fmt.replace('f','I'))
        floats=struct.unpack('<'+fmt,struct.pack('<'+fmt.replace('f','I'),*values))
        need(all(map(math.isfinite,floats)),'nonfinite collision coordinate')
        return floats


def primitives(raw,vertex_count):
    """Decode the observed native triangle/quad stream, including cumulative deltas."""
    result={};at=0
    while at<len(raw):
        need(at+3<=len(raw),'primitive header extent')
        count,mode=raw[at+2]>>3,raw[at+2]&7
        need(count in (3,4) and mode in (0,1,3),'unwitnessed primitive encoding')
        size=(count+3 if mode==0 else count+4 if mode==1 else 2*count+3)
        need(at+size<=len(raw),'primitive payload extent');p=raw[at+3:at+size]
        if mode==0:indices=tuple(p)
        elif mode==3:indices=tuple(v[0] for v in struct.iter_unpack('>H',p))
        else:
            values=[int.from_bytes(p[:2],'big')]
            for delta in p[2:]:values.append(values[-1]+(delta-256 if delta>=128 else delta))
            indices=tuple(values)
        need(len(indices)==count and all(0<=i<vertex_count for i in indices),'collision primitive vertex index')
        result[at]=indices;at+=size
    return result


def validate_tree(offsets,branches,leaves,polygons):
    need(all(v in polygons for v, in offsets),'octree primitive offset')
    n=len(branches)+len(leaves)
    need(all(v<n for row in branches for v in row),'octree child index')
    for start,count in leaves:
        need(count>0 and (start in polygons if count==1 else start+count<=len(offsets)),'octree leaf extent')
    # Original branches may share descendants. Check the actual DAG rather
    # than rejecting repeated node visits or recursing on attacker data.
    state={};pending=[(0,False)] if n else []
    while pending:
        key,done=pending.pop()
        if done:state[key]=2;continue
        need(state.get(key)!=1,'octree cycle')
        if state.get(key)==2:continue
        state[key]=1;pending.append((key,True))
        if key<len(branches):pending.extend((v,False) for v in branches[key] if v)
    need(len(state)==n,'unreachable octree node')


def convert_block(raw,at,source,target,*,outer_count=True):
    """Return end offset, serialized block, and authenticated structural counts."""
    r=Reader(raw,source,target,at)
    if outer_count:
        need(r.take('I')==(1,),'single collision block count')
    need(r.take('2IHIIHI')==HEADER[1:],'EColOctree class table')
    count,=r.take('I');blob=r.bytes(count);r.out.extend(blob)
    offsets=r.array('I');branches=r.array('8H');leaves=r.array('2I')
    bounds=r.floats('6f');need(all(a<=b for a,b in zip(bounds[:3],bounds[3:])),'octree bounds')
    need(r.take('BI')==(0xb7,0),'EColOctree object terminator/root')
    nv,flag=r.take('IB');need(flag==0 and nv<=(len(raw)-r.at)//12,'collision vertex array extent/format')
    for _ in range(nv):r.floats('3f')
    polygons=primitives(blob,nv);validate_tree(offsets,branches,leaves,polygons)
    ranges=r.array('4I')
    for end,start,_,_ in ranges:need(end in polygons and start in polygons and end>=start,'collision range extent')
    r.take('I') # preserve opaque model selector, not an assumed range index
    counts={'blocks':1,'primitive_bytes':len(blob),'primitives':len(polygons),'offsets':len(offsets),
            'branches':len(branches),'leaves':len(leaves),'vertices':nv,'ranges':len(ranges)}
    return r.at,bytes(r.out),counts


def prefix(raw,at,source,target):
    """The simple non-skeletal prefix preceding the collision graph."""
    need(96<=at<=len(raw),'model collision prefix extent')
    n,=struct.unpack_from(source+'I',raw,64)
    need(n<=1024 and at==96+4*n,'unsupported collision prefix arrays')
    shift=4*n;pre=raw[:at];plain=pre[:64]+bytes(4)+pre[68+shift:]
    bounds=struct.unpack_from(source+'12f',plain)
    need(plain[:24]==plain[24:48] and all(map(math.isfinite,bounds)) and all(a<=b for a,b in zip(bounds[:3],bounds[3:6])),'model collision bounds')
    need(all(v in (0,1) for v in plain[48:50]) and not any(plain[50:56]+plain[60:76]+plain[78:86]) and plain[94]==0 and plain[95] in (0,1),'unsupported collision prefix fields')
    lane,=struct.unpack_from(source+'H',plain,76)
    need(lane==65535 if plain[48]==0 else lane<=123,'model collision index lane')
    need(all(map(math.isfinite,struct.unpack_from(source+'2f',plain,86))),'model collision scalar fields')
    result=bytearray(pre)
    if source!=target:
        for start,size in [(j,4) for j in range(0,48,4)]+[(56,4),(64,4)]+[(68+4*j,4) for j in range(n)]+[(76+shift,2),(86+shift,4),(90+shift,4)]:
            result[start:start+size]=pre[start:start+size][::-1]
    return bytes(result)


def convert_footer(raw,source,target):
    need(source in ('<','>') and target in ('<','>') and len(raw)>=96,'collision footer extent/order')
    n,=struct.unpack_from(source+'I',raw,64);at=96+4*n
    pre=prefix(raw,at,source,target)
    end,block,counts=convert_block(raw,at,source,target)
    need(raw[end:]==struct.pack(source+'4I',*TRAILER),'unsupported nonempty final model object')
    return pre+block+struct.pack(target+'4I',*TRAILER),counts


def audit(paths,out):
    raw={k:Path(paths[k]).read_bytes() for k in KEYS}
    need(all(sha(raw[k])==PINS[k] for k in KEYS),'original model/executable identity')
    exe=raw['pc_exe']
    # pin class registration, original deserializer, compressed-primitive size
    # reader and native u16 child access in the original x86 image.
    for va,code in ((0x5e5331,b'\x68\x0c\x39\x80\x00'),(0x5e3b1a,b'\x55\x8b\xec'),(0x5e3164,b'\x0f\xb6\x41\x02'),(0x5e4042,b'\x0f\xb7\x3c\x41')):
        off=va-0x401000+0x200;need(exe[off:off+len(code)]==code,'native collision reader witness')
    counts={};records={};complete={};orig_ids={}
    for label,order,target in (('pc','<','>'),('xb','>','<')):
        idx=evidence.groups(raw[label+'_index'],order);arc=raw[label+'_models'];ids=idx['Models'];orig_ids[label]=set(ids)
        evidence.checked_arc(arc,ids);stats=Counter();rows={};whole={};header=struct.pack(order+HEADER_FMT,*HEADER)
        for key in sorted(ids):
            source=evidence.record(arc,ids,key);name,at,m=surfaces(source,key,order,idx['Textures']);end,_=read(source,at,order,len(m));tail=source[end:]
            # Only locate the exact versioned class table inside the bounded
            # footer. Whole-footer conversion separately requires the exact
            # sequential prefix, not this isolated-object lookup.
            start=tail.find(header,90)
            if start<0:continue
            need(tail.find(header,start+1)<0,'ambiguous EColOctree class table')
            stop,native,c=convert_block(tail,start,order,target)
            back,original,c2=convert_block(native,0,target,order)
            need(back==len(native) and original==tail[start:stop] and c==c2,'collision block byte roundtrip')
            stats.update(c)
            row={'id':key,'name':name,'offset':end+start,'size':stop-start,'source_sha256':sha(original),'native_sha256':sha(native),'counts':c}
            try:payload,fc=convert_footer(tail,order,target)
            except ValueError as err:row['whole_footer_deferred']=str(err)
            else:
                need(fc==c and convert_footer(payload,target,order)==(tail,c),'complete collision footer byte roundtrip')
                stats['whole_footers']+=1;whole[key]=(sha(tail),sha(payload));row['whole_footer_native_sha256']=sha(payload)
                if order=='>':(out/f'{key:08x}.footer').write_bytes(payload)
            rows[key]=row
        counts[label]=dict(stats);records[label]=rows;complete[label]=whole
    expected={'pc':{'blocks':920,'primitive_bytes':396679,'primitives':57932,'offsets':283777,'branches':16352,'leaves':58964,'vertices':136997,'ranges':2851},
              'xb':{'blocks':2911,'primitive_bytes':2732080,'primitives':382598,'offsets':2354864,'branches':151906,'leaves':475109,'vertices':804566,'ranges':9042}}
    need(all({k:v for k,v in counts[label].items() if k!='whole_footers'}==expected[label] for label in expected),'original collision corpus drift')
    shared=complete['pc'].keys()&complete['xb'].keys();same=sum(complete['pc'][k][0]==complete['xb'][k][1] for k in shared)
    return {'format':'HulkPC-model-collision-codec-v1','source_pins':{k:PINS[k] for k in KEYS},'counts':counts,'shared_whole_footers':len(shared),'exact_pc_whole_footers':same,
            'xbox_only_whole_footers':len(complete['xb'].keys()-orig_ids['pc']),'records':{k:list(v.values()) for k,v in records.items()},'whole_model_serialization_verified':False,'runtime_verified':False,'installation_approved':False}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in KEYS:p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    p.add_argument('--out',type=Path,required=True);a=p.parse_args();out=a.out.resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=v and out not in v.parents and v not in out.parents for v in (root,*(getattr(a,k).resolve() for k in KEYS))),'private new output required')
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';stage.mkdir();footers=stage/'footers';footers.mkdir();report=audit(vars(a),footers)
        (stage/'report.json').write_text(json.dumps(report,separators=(',',':'))+'\n');stage.rename(out)
    print(json.dumps({k:v for k,v in report.items() if k not in ('records','source_pins')},indent=2))
