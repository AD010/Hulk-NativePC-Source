#!/usr/bin/env python3
"""Compact the verified run 330 specialized PS into an independently checked bank."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import tempfile
import zipfile

from compile_sm3_world_gamma_bank import REQUEST_SHA, REPORT_SHA, PLAN_SHA, validate_requests, variant_bindings
from stage_sm3_runtime_bank import ABI_SHA, parse_abi, members, check_native
from pack_sm3_binding_abi import encode_op

ZIP_SHA='bfda7368a41d48d0c91ec0a8f5c547b0321821184ef4fdc0d330c79b1cf5985c'

def need(ok, why):
    if not ok:
        raise ValueError(why)

def sha(b):
    return hashlib.sha256(b).hexdigest()

def build(candidate, base):
    need(candidate.stat().st_size==228695 and sha(candidate.read_bytes())==ZIP_SHA,'run 330 identity')
    abi=(base/'HSM3ABI1.bin').read_bytes()
    need(sha(abi)==ABI_SHA,'base ABI identity')
    programs,_=parse_abi(abi)
    start=24+80*len(programs)
    pairs={(e,o):(v,a,b) for e,o,v,a,b in struct.iter_unpack('<5I',abi[start:start+20*2597])}
    from sm3_native_reflection import reflect
    vertices={}
    rows=[];ops=[];codes=bytearray();seen=set();requests={}
    with zipfile.ZipFile(candidate) as z:
        index=members(z)
        need(index['report.json'].file_size<16*1024*1024,'report extent')
        report=json.loads(z.read(index['report.json']))
        need(report['format']=='HulkPC-world-gamma-native-candidate-v1' and
             report['source_request_sha256']==REQUEST_SHA and
             report['source_report_sha256']==REPORT_SHA and report['source_plan_sha256']==PLAN_SHA and
             all(report[k]==98 for k in ('expected','compiled_and_reflected','bindings_classified','base_pairs_linked')) and
             len(report['results'])==98,'run 330 coverage')
        for r in sorted(report['results'],key=lambda r:(r['effect'],r['ordinal'],r['mask'],r['result']['variant'])):
            e,o,mask=r['effect'],r['ordinal'],r['mask']
            info=r['result'];source=info['source'];variant=info['variant']
            need(variant in ('alpha0','alpha1') and info['status']=='compiled_candidate' and
                 not any(k in info for k in ('reflection_rejected','binding_rejected')),'candidate rejection')
            alpha=int(variant[-1]);key=(e,o,mask,alpha)
            need(key not in seen and 0<mask<=65535 and (e,o) in pairs,'specialized pass identity')
            seen.add(key)
            v,a,b=pairs[e,o]
            need(programs[a][0]==programs[b][0]==source,'base source PS mismatch')
            vs,digest,stage,_,name=programs[v]
            if v not in vertices:
                code=(base/'programs'/name).read_bytes()
                need(sha(code)==digest and stage==1,'base vertex digest')
                check_native(code,1)
                vertices[v]=dict(bytecode_sha256=digest,reflection=reflect(code,1))
            row=dict(effect=e,ordinal=o,stage=2,mask=mask,source_sha256=source)
            requests[e,o,mask]=row
            leaf=f'{source}.{mask:04x}/{source}.{variant}.ps_3_0.bin'
            member=index[leaf]
            need(12<=member.file_size<=524288,'specialized code extent')
            native=z.read(member)
            check_native(native,2)
            need(len(native)==info['bytes'] and sha(native)==info['bytecode_sha256'],'specialized code identity')
            checked=variant_bindings(row,info,native,vertices[v])
            need(checked==info['specialized_bindings'],'specialized ABI drift')
            start_op=len(ops);occupied=set()
            for op in checked['binding_recipe']['operations']:
                packed=encode_op(op,2)
                kind,_,reg,count,_=packed
                slots={(kind>=11,i) for i in range(reg,reg+count)}
                need(not occupied.intersection(slots),'overlapping specialized ABI')
                occupied.update(slots);ops.append(packed)
            need(len(ops)-start_op<=256,'operation count')
            rows.append(struct.pack('<4I',e,o,mask,alpha)+bytes.fromhex(source)+bytes.fromhex(sha(native))+
                        struct.pack('<4I',start_op,len(ops)-start_op,len(codes),len(native)))
            codes.extend(native)
    validate_requests(list(requests.values()))
    need(len(rows)==98 and len(requests)==49 and all((e,o,m,a) in seen for e,o,m in requests for a in (0,1)),
         'alpha coverage')
    return (b'HSM3GNV1'+struct.pack('<4I',1,len(rows),len(ops),len(codes))+
            bytes.fromhex(ABI_SHA)+b''.join(rows)+b''.join(struct.pack('<5I',*op) for op in ops)+codes)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('candidate','base','out'):p.add_argument('--'+n,type=Path,required=True)
    a=p.parse_args();out=a.out.resolve();root=Path(__file__).resolve().parents[3]
    need(not out.exists() and out!=root and root not in out.parents,'fresh private output required')
    data=build(a.candidate,a.base)
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as t:
        f=Path(t)/'HSM3GNV1.bin';f.write_bytes(data);f.rename(out)
    print(json.dumps(dict(programs=98,bytes=len(data),sha256=sha(data),runtime_verified=False)))
