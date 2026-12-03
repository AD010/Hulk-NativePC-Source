#!/usr/bin/env python3
"""Compact source material runs for the native pass binder. No game values."""
import argparse
import hashlib
import json
import struct
import zlib
from pathlib import Path
from collections import Counter

EXPECTED_SHA='d33534af3c22f7b5bf1e7ccf3484570725ff6ff8fca00986d87ce9c70fb00c92'


def need(ok,msg):
    if not ok:raise ValueError(msg)


def encode(report):
    need(report['format']=='HulkPC-original-material-sources-v1' and report['runtime_verified'] is False,'source report identity')
    passes=report['platforms']['xbox'];need(len(passes)==2597,'source pass count')
    headers=[];runs=[];keys=set();counts=Counter()
    for p in sorted(passes,key=lambda v:(v['effect'],v['ordinal'])):
        key=(p['effect'],p['ordinal']);slots=p['group_slots']
        need(key not in keys and len(slots)==3 and slots[0]==83 and 0<=slots[1]<=4095 and slots[2]==34,'pass or group extent')
        keys.add(key);first=len(runs)
        for stage,name in ((1,'vs'),(2,'ps')):
            seen=set();stage_data=p['stages'][name]
            for b in stage_data['bindings']+stage_data['special']:
                rs,reg,count=b['register_set'],b['register'],b['registers']
                special=b['source']=='separate_render_pixel_offset'
                group,slot=(3,0) if special else (b['parameter_group'],b['parameter_slot'])
                h=zlib.crc32(b['name'].encode('ascii'))
                if special:need((stage,rs,reg,count,b['name'])==(2,2,0,1,'RenderPixelOffset'),'special input identity')
                else:need(0<=group<3 and b['name_crc32']==h and b['encoded_parameter']&511==slot,'parameter identity')
                limit={0:16,2:256 if stage==1 else 224,3:4 if stage==1 else 16}[rs];bound=1 if special else slots[group]
                span={(rs,i) for i in range(reg,reg+count)}
                need(0<=reg<limit and 0<count<=limit-reg and 0<=slot<bound and count<=bound-slot and not seen&span,'run extent/overlap')
                seen.update(span);runs.append(struct.pack('<7I',stage,rs,group,slot,reg,count,h));counts['special' if special else str(rs)]+=1
        headers.append(struct.pack('<7I',*key,*slots,first,len(runs)-first))
    need(counts=={'2':22274,'3':4420,'0':6,'special':432},'source run coverage')
    result=b'HSM3MAT1'+struct.pack('<3I',1,len(headers),len(runs))+b''.join(headers)+b''.join(runs)
    need(hashlib.sha256(result).hexdigest()==EXPECTED_SHA,'source material table identity')
    return result


def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--source-report',type=Path,required=True);p.add_argument('--out',type=Path,required=True);a=p.parse_args()
    root=Path(__file__).resolve().parents[3];out=a.out.resolve()
    need(not out.exists() and out!=root and root not in out.parents,'private new output required')
    data=encode(json.loads(a.source_report.read_text(encoding='utf-8')))
    out.parent.mkdir(parents=True,exist_ok=True)
    with out.open('xb') as f:f.write(data)


if __name__=='__main__':main()
