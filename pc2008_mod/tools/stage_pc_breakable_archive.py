#!/usr/bin/env python3
"""Stage a private PC-native QuickData generation from the typed BreakableData corpus.

Only records whose typed direct references exist in the original PC index
or an authenticated native particle candidate qualify. Shared replacements additionally require the same verified PC root
type and are opt-in. This is NOT proof of transitive or gameplay compatibility.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'bridge'/'tools'))
import build_hulk_pc_bridge as world
import breakable_codec as codec
import audit_pc_world_witnesses as evidence


def need(ok,message):
    if not ok:raise ValueError(message)


def xbox_names(raw,rows):
    evidence.checked_arc(raw,rows)
    end=struct.unpack_from('<I',raw)[0]
    n,=struct.unpack_from('>I',raw,end)
    need(n==len(rows),'Xbox directory count')
    at=end+4;names={};previous=-1
    for _ in range(n):
        need(at+12<=len(raw),'Xbox directory extent')
        key,off,size=struct.unpack_from('>III',raw,at);at+=12
        stop=raw.find(b'\0',at,min(at+240,len(raw)))
        need(stop>at and stop+13<=len(raw),'Xbox directory name extent')
        name=raw[at:stop];at=stop+13
        need(previous<key and rows.get(key)==(off,size,0) and evidence.crc(name)==key,
             'Xbox directory identity')
        previous=key;names[key]=name
    need(len(raw)%32==0 and len(raw)-at<32 and not any(raw[at:]),'Xbox directory padding')
    return names


PARTICLE_PINS={'index.ind':'9ad3d38c8e55ef4a1db05be4a25412d991eda6a74afd24a35dba902ccc50bd9b',
               'PCLEFFEC.ARC':'06b5b074b5cf39fc61c650a90a294cf0fc62c38fe276d749ee33f7349b683e6a'}


def particle_generation(path,pc):
    data=Path(path)/'Data'
    index=(data/'index.ind').read_bytes();arc=(data/'PCLEFFEC.ARC').read_bytes()
    need(codec.sha(index)==PARTICLE_PINS['index.ind'] and codec.sha(arc)==PARTICLE_PINS['PCLEFFEC.ARC'],
         'particle generation identity')
    target=dict(world.parse_index(index))
    need(list(target)==list(pc) and all(target[g]==pc[g] for g in pc if g!='PclEffects'),
         'unrelated particle index mutation')
    rows=target['PclEffects'];old=pc['PclEffects']
    need(len(rows)==346 and len(old)==310 and all(rows.get(k)==v for k,v in old.items()) and
         all(v[0]>=639347 for k,v in rows.items() if k not in old),'particle append-only inventory')
    world.parse_arc_footer(arc,rows)
    return target,arc


def select(pc,pr,ps,xb,xr,xs,replace_shared,target=None):
    expanded=target is not None
    target=target if expanded else pc
    need(not expanded or not replace_shared,'particle generation requires original shared QuickData preservation')
    need(ps==xs,'original metadata schemas differ')
    rows=pc['QuickDatas'];source=xb['QuickDatas'];names=xbox_names(xr,source)
    stats=Counter();candidates={};audit=[]
    for key in sorted(source):
        record=evidence.record(xr,source,key)
        try:h,d,fix,string=codec.envelope(record,'>')
        except ValueError:continue
        if 0 not in fix or string(fix[0])!=codec.PREFIX+b'Data':continue
        payload,refs,counts=codec.convert(record,'>','<',xb,ps)
        need(codec.convert(payload,'<','>',xb,ps)==(record,refs,counts),'source roundtrip')
        stats['source']+=1
        missing=[(group,k) for group,k in sorted(refs) if k not in target[group]]
        row={'id':key,'source_sha256':codec.sha(record),'native_sha256':codec.sha(payload),
             'direct_refs':[{'group':g,'id':k} for g,k in sorted(refs)],
             'missing':[{'group':g,'id':k} for g,k in missing]}
        if missing:
            reason='missing_direct_ids'
        else:
            # Validate the converted record against the actual target index,
            # not just the original Xbox index.
            need(codec.convert(payload,'<','>',target,ps)==(record,refs,counts),'PC reference validation')
            stats['direct_ids_resolved']+=1
            if key in rows:
                old=evidence.record(pr,rows,key)
                if old==payload:reason='identical'
                else:
                    existing=codec.convert(old,'<','>',pc,ps)
                    need(existing is not None,'shared ID has different PC root')
                    need(codec.convert(existing[0],'>','<',pc,ps)[0]==old,'PC root roundtrip')
                    reason='shared_replaced' if replace_shared else 'shared_preserved'
            else:reason='added'
            if reason in ('shared_replaced','added'):
                candidates[key]=(names[key],payload)
        row['status']=reason;stats[reason]+=1;audit.append(row)
    expected={'source':818,'direct_ids_resolved':100,'missing_direct_ids':718,'identical':32,
              'added':6,'shared_replaced' if replace_shared else 'shared_preserved':62}
    if expanded:expected.update(direct_ids_resolved=112,missing_direct_ids=706,added=7,shared_preserved=73)
    need(stats==expected,'original destruction corpus drift')
    return candidates,dict(stats),audit


def pack(pc,raw,candidates):
    original=pc['QuickDatas']
    end,names=world.parse_arc_footer(raw,original)
    need(world.pack_arc_footer(original,names,end)==raw[end:],'PC footer roundtrip')
    rows=dict(original);result=bytearray(raw[:end])
    for key,(name,payload) in sorted(candidates.items()):
        need(evidence.crc(name)==key and 0<len(payload)<=4<<20,'candidate record')
        if key in original:
            need(names[key][0].upper()==name.upper(),'shared resource name mismatch')
        else:
            # New record has no authored PC timestamp. Use the existing
            # append-only PC archive convention, not raw Xbox metadata.
            names[key]=(name,b'\0'*8)
        rows[key]=(len(result),len(payload),0);result.extend(payload)
    directory=len(result)
    result.extend(world.pack_arc_footer(rows,names,directory))
    struct.pack_into('<I',result,0,directory)
    need(len(result)<=world.ARC_LIMIT,'PC archive bound')
    world.parse_arc_footer(result,rows)
    need(result[4:end]==raw[4:end],'original payload region changed')
    for key,old in original.items():
        if key not in candidates:need(rows[key]==old,'unselected resource changed')
    for key,(_,payload) in candidates.items():
        need(evidence.record(result,rows,key)==payload,'packed payload mismatch')
    groups=[(name,rows if name=='QuickDatas' else values) for name,values in pc.items()]
    index=world.pack_index(groups)
    need(world.parse_index(index)==groups,'candidate index roundtrip')
    return bytes(result),index


def prepare(pc_index,pc_quickdatas,pc_metadata,xbox_index,xbox_quickdatas,xbox_metadata,out,replace_shared=False,particle_candidate=None):
    pc,pr,ps=codec.load(pc_index,pc_quickdatas,pc_metadata,'<')
    xb,xr,xs=codec.load(xbox_index,xbox_quickdatas,xbox_metadata,'>')
    target,particles=particle_generation(particle_candidate,pc) if particle_candidate is not None else (None,None)
    candidates,stats,audit=select(pc,pr,ps,xb,xr,xs,replace_shared,target)
    raw,index=pack(target if target is not None else pc,pr,candidates)
    out=Path(out).resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and out!=root and root not in out.parents,'private new output required')
    out.parent.mkdir(parents=True,exist_ok=True)
    report={'format':'HulkPC-breakable-data-candidate-v1','counts':stats,
            'files':{'QUICKDAT.ARC':codec.sha(raw),'index.ind':codec.sha(index)},
            'source_index_sha256':world.SHA256_PC_INDEX,
            'shared_replacements_enabled':replace_shared,'transitive_dependencies_verified':False,
            'live_game_verified':False,'installation_approved':False,'records':audit}
    if particles is not None:
        report.update(format='HulkPC-breakable-particle-candidate-v1',particle_source_pins=PARTICLE_PINS,
                      particle_material_runtime_verified=False)
        report['files']['PCLEFFEC.ARC']=codec.sha(particles)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'candidate';data=stage/'Data';data.mkdir(parents=True)
        (data/'QUICKDAT.ARC').write_bytes(raw);(data/'index.ind').write_bytes(index)
        if particles is not None:(data/'PCLEFFEC.ARC').write_bytes(particles)
        (stage/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
        stage.rename(out)
    return {k:v for k,v in report.items() if k!='records'}


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for label in ('pc','xbox'):
        for name in ('index','quickdatas','metadata'):p.add_argument('--'+label+'-'+name,type=Path,required=True)
    p.add_argument('--out',type=Path,required=True)
    p.add_argument('--replace-shared',action='store_true')
    p.add_argument('--particle-candidate',type=Path,help='pinned experimental 346-effect native generation')
    a=p.parse_args()
    print(json.dumps(prepare(a.pc_index,a.pc_quickdatas,a.pc_metadata,a.xbox_index,a.xbox_quickdatas,a.xbox_metadata,a.out,a.replace_shared,a.particle_candidate),indent=2))
