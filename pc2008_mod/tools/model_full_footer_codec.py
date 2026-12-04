#!/usr/bin/env python3
"""Sequential retail model-footer conversion including arrays of octrees.

The native 0x5e68f7 writer and 0x5e69b8 reader consume two counts and
then their sum of four-float vectors. Preserve vector bits, not guessed
geometry semantics. Existing single-octree codec remains compatible.
Unknown prefix object graphs are excluded from admission.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
import tempfile

import audit_pc_world_witnesses as evidence
from audit_model_material_layout import PINS, need, surfaces
from model_mesh_groups import read
import model_footer_codec as simple
import model_footer_keys as keyed
import model_collision_codec as collision

KEYS=('pc_index','pc_models','pc_exe','xb_index','xb_models')


def convert_trailer(raw,source,target):
    r=collision.Reader(raw,source,target,0)
    magic,version,n1,n2=r.take('4I')
    need((magic,version)==(0x5abad902,1),'model vector trailer identity')
    need(len(raw)-r.at==16*(n1+n2),'model vector trailer extent')
    for _ in range(n1+n2):r.floats('4f')
    return bytes(r.out),n1,n2


def convert(raw,source,target):
    need(source in ('<','>') and target in ('<','>') and len(raw)>=116,'model footer extent/order')
    n,=struct.unpack_from(source+'I',raw,64)
    if len(raw)==116:return simple.convert(raw,source,target),{'simple':1}
    if 0<n<=1024 and len(raw)==116+4*n:return keyed.convert(raw,source,target),{'keyed':1}
    at=96+4*n;pre=collision.prefix(raw,at,source,target)
    need(at+4<=len(raw),'collision block count extent')
    count,=struct.unpack_from(source+'I',raw,at);at+=4
    need(1<=count<=128,'collision block count')
    out=bytearray(pre+struct.pack(target+'I',count));stats=Counter()
    for _ in range(count):
        at,block,c=collision.convert_block(raw,at,source,target,outer_count=False)
        out.extend(block);stats.update(c)
    trailer,n1,n2=convert_trailer(raw[at:],source,target);out.extend(trailer)
    stats.update(collision_footers=1,multi=int(count>1),nonempty_trailer=int(n1+n2>0),vectors=n1+n2,second_count_nonzero=int(n2>0))
    return bytes(out),dict(stats)


def sha(raw):return hashlib.sha256(raw).hexdigest()


def audit(paths,output):
    raw={k:Path(paths[k]).read_bytes() for k in KEYS}
    need(all(sha(raw[k])==PINS[k] for k in KEYS),'original source identity')
    exe=raw['pc_exe']
    # Native writer: add both counts, iterate each vector, call float writer.
    # Native reader: read both counts, add them, call vector reader per entry.
    for va,code in ((0x5e68ff,b'\x8b\x46\x10\x03\x46\x14'),(0x5e6946,b'\xe8\x15\x51\x02\x00'),(0x5e6a07,b'\x03\xc1'),(0x5e6a2f,b'\xe8\xdc\x50\x02\x00')):
        off=va-0x401000+0x200;need(exe[off:off+len(code)]==code,'native vector array witness')
    report={};all_ids={};admitted={}
    for label,order,target in (('pc','<','>'),('xb','>','<')):
        idx=evidence.groups(raw[label+'_index'],order);arc=raw[label+'_models'];ids=idx['Models'];all_ids[label]=set(ids)
        evidence.checked_arc(arc,ids);stats=Counter();records=[];deferred=[];admitted[label]=set()
        for key in sorted(ids):
            r=evidence.record(arc,ids,key);name,start,mats=surfaces(r,key,order,idx['Textures']);end,_=read(r,start,order,len(mats));tail=r[end:]
            try:native,c=convert(tail,order,target)
            except (ValueError,struct.error) as exc:
                deferred.append({'id':key,'name':name,'reason':str(exc),'footer_sha256':sha(tail)});continue
            need(convert(native,target,order)==(tail,c),'full model footer roundtrip')
            admitted[label].add(key);stats.update(c);stats['whole_footers']+=1
            records.append({'id':key,'name':name,'source_sha256':sha(tail),'native_sha256':sha(native),'counts':c})
            if order=='>':(output/f'{key:08x}.footer').write_bytes(native)
        report[label]={'counts':dict(stats),'models':len(ids),'deferred':deferred,'records':records}
    for label,expected in (('pc',(1815,1016,14,2,122,8)),('xb',(4157,3105,24,27,2040,17))):
        counts=report[label]['counts'];actual=tuple(counts[k] for k in ('whole_footers','blocks','multi','nonempty_trailer','vectors'))+(len(report[label]['deferred']),)
        need(actual==expected,'original full-footer census drift: '+label)
    return {'format':'HulkPC-full-model-footer-codec-v1','source_pins':{k:PINS[k] for k in KEYS},'platforms':report,'xbox_only_footers':len(admitted['xb']-all_ids['pc']),'complete_model_serialization_verified':False,'runtime_verified':False,'installation_approved':False}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for k in KEYS:p.add_argument('--'+k.replace('_','-'),type=Path,required=True)
    p.add_argument('--out',type=Path,required=True);a=p.parse_args();out=a.out.resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and all(out!=v and out not in v.parents and v not in out.parents for v in (root,*(getattr(a,k).resolve() for k in KEYS))),'private new output required')
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';stage.mkdir();footers=stage/'footers';footers.mkdir();report=audit(vars(a),footers)
        (stage/'report.json').write_text(json.dumps(report,separators=(',',':'))+'\n');stage.rename(out)
    print(json.dumps({k:{'counts':v['counts'],'models':v['models'],'deferred':len(v['deferred'])} for k,v in report['platforms'].items()},indent=2))
