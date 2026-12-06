#!/usr/bin/env python3
"""Build a private, exact original source destruction-stage to geometry directory.

The source record must pass the existing typed BreakableData codec and
roundtrip before it can select a geometry row. Not a live game hook.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

PINS = {
    'indexPC.ind': '3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a',
    'index(3).ind': 'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
    'QDMETADA(1).ARC': 'c45edfa83e775ce553307415eaa87b4fac487bf68ef35df8121c5f2422ba57dd',
    'QDMETADA.ARC': 'adb01255c60ee87bf9fb23a8018dd13a02b8cd368f0f652863844442be0f8ec7',
    'QUICKDAT(2).ARC': '0fc4d0354772c0430a410d6d4ca242c5a9cd7dc4a33dcf9dad677ae820f2acbb',
    'MODELS.ARC': 'dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c',
    'HSM3GIX1.bin': 'ea23cbad5b91f9c687db793d91beabb5cbb252cd3f79ea97f090f358fff55b92',
}
GEN17_INDEX = '236e6966b4976f92a6a0323a89f165bff6499dbfd2439292b4be2c95e2c57c3e'
GEN17_QD = 'bffc0905955765f27ba79366cc874f82ee1f78b655d964f2635a7aa0a5bcb48c'

def require(ok, message):
    if not ok:
        raise ValueError(message)

def sha(data):
    return hashlib.sha256(data).digest()

def pinned(path, expected):
    data = Path(path).read_bytes()
    require(sha(data).hex() == expected, 'source identity: ' + str(path))
    return data

def stage_words(raw, order, envelope, prefix):
    h, d, fixes, string = envelope(raw, order)
    require(0 in fixes and string(fixes[0]) == prefix+b'Data', 'root class')
    u = lambda at: struct.unpack_from(order+'I', d, at)[0]
    start = u(56)
    require(start >= 64 and start % 4 == 0 and start <= h[6], 'stage offset')
    count = u(start-4)
    require(0 < count <= 10000 and count*92 <= h[6]-start, 'stage extent')
    rows = []
    for at in range(start, start+count*92, 92):
        require(at in fixes and string(fixes[at]) == prefix+b'Stage' and u(at)==0, 'stage class')
        rows.append((at, *struct.unpack_from(order+'5I', d, at+44)))
    require({r[0] for r in rows} == {at for at, v in fixes.items() if string(v)==prefix+b'Stage'},
            'stage fixup coverage')
    return rows

def build(records, model_reader, geometry, envelope, prefix, target, native_qd_reader):
    """Pure generation from already validated source records and pinned input bytes."""
    require(len(records)==818 and sha(geometry).hex()==PINS['HSM3GIX1.bin'], 'corpus identity')
    require(geometry[:8]==b'HSM3GIX1' and struct.unpack_from('<IIQ',geometry,8)==(1,17143,198593434)
            and len(geometry)==24+17143*184, 'geometry header')
    spans={}
    for row, at in enumerate(range(24,len(geometry),184)):
        model, group, mesh, surface, cls, source_offset, nv, ni, stride, attrs, size, palette, offset = struct.unpack_from('<12IQ',geometry,at)
        digest=geometry[at+56:at+88]
        if model not in spans:
            spans[model]=[row,0,digest,0]
        first,n,known,skinned=spans[model]
        require(row==first+n and known==digest, 'geometry model range')
        spans[model]=[first,n+1,known,skinned+bool(palette)]
    record_rows=bytearray(); stage_rows=bytearray(); fixture=bytearray()
    previous=0; first_stage=0; closed=0; exact_qd=0
    missing=set(); unique=set(); zero_model=0;zero_havok=0
    model_hashes={}
    for q,(source,native,refs,counts) in sorted(records.items()):
        require(q>previous and len(source)==len(native) and len(native)<=4<<20, 'record identity')
        previous=q
        ss=stage_words(source,'>',envelope,prefix)
        require(ss==stage_words(native,'<',envelope,prefix) and len(ss)==counts['Stage'], 'stage endian identity')
        require({('Models',v[1]) for v in ss if v[1]}=={(g,i) for g,i in refs if g=='Models'} and
                {('Havoks',v[2]) for v in ss if v[2]}=={(g,i) for g,i in refs if g=='Havoks'},
                'stage model/havok ownership')
        record_rows.extend(struct.pack('<4I',q,first_stage,len(ss),len(native))+sha(source)+sha(native))
        fixture.extend(native)
        first_stage+=len(ss)
        blocked=[(g,i) for g,i in refs if i not in target[g]]
        require(all(g=='Models' for g,i in blocked), 'nonmodel dependency')
        missing.update(i for g,i in blocked)
        closed+=not blocked
        if q in target['QuickDatas']:
            exact_qd+=native_qd_reader(q)==native
        for at,model,havok,instance,main,disabled in ss:
            zero_model+=not model;zero_havok+=not havok
            if model:
                unique.add(model)
                if model not in model_hashes:model_hashes[model]=sha(model_reader(model))
                digest=model_hashes[model]
                first,n,known,_=spans.get(model,(0,0,digest,0))
                require(digest==known,'source mesh/model hash')
            else:
                first=n=0;digest=bytes(32)
            stage_rows.extend(struct.pack('<8I',at,model,havok,instance,main,disabled,first,n)+digest)
    require((first_stage,closed,len(missing),len(unique),zero_model,zero_havok,exact_qd)==
            (1709,338,812,1564,54,88,228),'generation17 census')
    require(all(m in spans for m in missing),'missing model has no geometry')
    meshes=sum(spans[m][1] for m in missing);skinned=sum(spans[m][3] for m in missing)
    require((meshes,skinned)==(4275,29),'missing model geometry census')
    bank=b'HSM3BST1'+struct.pack('<4I',1,len(records),first_stage,0)+record_rows+stage_rows
    report=dict(records=len(records),stages=first_stage,source_model_ids=len(unique),no_model_stages=zero_model,
                no_havok_stages=zero_havok,zero_mesh_models=len(unique-spans.keys()),
                direct_dependency_closures=closed,exact_canonical_qds_in_generation17=exact_qd,
                missing_models=len(missing),missing_model_meshes=meshes,missing_model_skinned_meshes=skinned,
                bytes=len(bank),sha256=sha(bank).hex(),canonical_fixture_sha256=sha(fixture).hex(),
                runtime_verified=False,installation_approved=False)
    return bank,bytes(fixture),report

def prepare(original, geometry, generation, out):
    import breakable_codec as codec
    import audit_pc_world_witnesses as evidence
    original,geometry,generation,out=map(Path,(original,geometry,generation,out))
    raw={name:pinned(original/name,pin) for name,pin in PINS.items() if name!='HSM3GIX1.bin'}
    gix=pinned(geometry,PINS['HSM3GIX1.bin'])
    target=evidence.groups(pinned(generation/'index.ind',GEN17_INDEX),'<')
    target_qd=pinned(generation/'QUICKDAT.ARC',GEN17_QD)
    pc=evidence.groups(raw['indexPC.ind'],'<')
    xb=evidence.groups(raw['index(3).ind'],'>')
    qd=raw['QUICKDAT(2).ARC'];models=raw['MODELS.ARC']
    evidence.checked_arc(qd,xb['QuickDatas']);evidence.checked_arc(models,xb['Models'])
    evidence.checked_arc(target_qd,target['QuickDatas'])
    ps={cl:codec.schema(evidence.record(raw['QDMETADA(1).ARC'],pc['QDMetadatas'],k),'<',cl)
        for cl,k in codec.META.items()}
    require(ps=={cl:codec.schema(evidence.record(raw['QDMETADA.ARC'],xb['QDMetadatas'],k),'>',cl)
                 for cl,k in codec.META.items()},'original metadata mismatch')
    records={}
    for q in sorted(xb['QuickDatas']):
        source=evidence.record(qd,xb['QuickDatas'],q)
        try: h,d,fix,string=codec.envelope(source,'>')
        except ValueError: continue
        if 0 not in fix or string(fix[0])!=codec.PREFIX+b'Data':continue
        native,refs,counts=codec.convert(source,'>','<',xb,ps)
        require(codec.convert(native,'<','>',xb,ps)==(source,refs,counts),'source roundtrip')
        records[q]=(source,native,refs,counts)
    bank,fixture,report=build(records,lambda m:evidence.record(models,xb['Models'],m),gix,codec.envelope,
                             codec.PREFIX,target,lambda q:evidence.record(target_qd,target['QuickDatas'],q))
    repo=Path(__file__).resolve().parents[2]
    out=out.resolve()
    require(not out.exists() and out!=repo and repo not in out.parents,'fresh private output required')
    out.mkdir(parents=True)
    (out/'HSM3BST1.bin').write_bytes(bank)
    # Canonical source record stream is private and is not an installable ARC.
    (out/'canonical_qds.bin').write_bytes(fixture)
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    return report

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('original','geometry','generation','out'):p.add_argument('--'+n,type=Path,required=True)
    print(json.dumps(prepare(**vars(p.parse_args())),indent=2))
