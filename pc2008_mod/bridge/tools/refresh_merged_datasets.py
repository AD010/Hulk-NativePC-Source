"""Synchronize embedded PC Dataset records with authenticated resource changes.

Private direct-Data candidate only. Never edit the original game or imply
that the complete engine dependency graph or D3D9 runtime has been verified.
"""
from collections import Counter
from contextlib import ExitStack
import mmap
from pathlib import Path
import struct
import sys

import build_hulk_pc_bridge as world
import install_pc_resources as installer

sys.path.insert(0, str(Path(__file__).resolve().parents[2]/'tools'))
from pc_dataset_codec import decode, encode_pc, need


def record(arc, rows, key):
    off, size, reserved = rows[key]
    need(not reserved and size > 0 and 4 <= off and off+size <= len(arc),
         'embedded witness record extent')
    return arc[off:off+size]


def refresh_record(raw, key, before, after, sources):
    """Use both original and new ARC bytes, even when index tuples match."""
    name, groups = decode(raw, '<', before, key)
    need(encode_pc(name, groups) == raw, 'noncanonical PC dataset envelope')
    updated = []
    counts = Counter()
    nested = set()
    for label, group, records in groups:
        dest = []
        for rid, payload in records:
            need(rid in after[group], 'merged index lost embedded ID')
            if group == 'Datasets':
                nested.add(rid)
            if group in sources:
                old_arc, new_arc = sources[group]
                old = record(old_arc, before[group], rid)
                new = record(new_arc, after[group], rid)
                if old != new:
                    need(payload == old or payload == new,
                         'embedded resource differs from both authenticated archives: %s/%08x' % (group,rid))
                    if payload != new:
                        payload = new
                        counts[group] += 1
            elif group != 'Datasets':
                need(before[group][rid] == after[group][rid],
                     'unwitnessed embedded resource redirect: %s/%08x' % (group,rid))
            dest.append((rid,payload))
        updated.append((label,group,dest))
    result = encode_pc(name,updated) if counts else raw
    need(decode(result,'<',after,key)==(name,updated),'merged dataset roundtrip')
    return result, counts, nested


def synchronize(data, original_data, before_groups, final_groups, selected, original_pins, final_pins):
    """Return updated index groups and exact counts after rewriting staged DATASETS."""
    before, after = dict(before_groups), dict(final_groups)
    data, original_data = Path(data), Path(original_data)
    need(before['Datasets']==after['Datasets'], 'unexpected dataset generation change')
    need(set(selected) <= {'Models','ShaderEffects','WaveBanks','FmodProjects'}, 'unsupported dataset refresh source')
    need(set(selected) <= before.keys() and set(selected) <= after.keys(), 'resource group missing')
    current = data/'DATASETS.ARC'
    temporary = data/'.DATASETS.refresh'
    need(not temporary.exists(), 'dataset staging path exists')
    installer.plain(current)
    counts = Counter()
    changed = set()
    nested = set()
    try:
        with ExitStack() as stack:
            def mapped(path, pin):
                installer.plain(path)
                file=stack.enter_context(path.open('rb'))
                arc=stack.enter_context(mmap.mmap(file.fileno(),0,access=mmap.ACCESS_READ))
                need(world.hash256(arc)==pin,'dataset witness archive mismatch: '+path.name)
                return arc
            src=mapped(current,final_pins['DATASETS.ARC'])
            end,names=world.parse_arc_footer(src,before['Datasets'])
            sources={}
            for group,filename in selected.items():
                old=mapped(original_data/filename,original_pins[filename])
                new=mapped(data/filename,final_pins[filename])
                world.parse_arc_footer(old,before[group])
                world.parse_arc_footer(new,after[group])
                sources[group]=(old,new)
            rows=dict(before['Datasets'])
            with temporary.open('xb') as output:
                for at in range(0,end,8<<20):
                    output.write(src[at:min(end,at+(8<<20))])
                for key in sorted(rows):
                    raw=record(src,before['Datasets'],key)
                    payload,delta,refs=refresh_record(raw,key,before,after,sources)
                    nested.update(refs)
                    if delta:
                        need(output.tell()+len(payload)<=world.ARC_LIMIT,'dataset payload archive limit')
                        rows[key]=(output.tell(),len(payload),0)
                        output.write(payload)
                        counts.update(delta)
                        changed.add(key)
                # Do not produce a stale recursive embedded Dataset graph.
                need(not changed & nested,'nested changed dataset requires explicit dependency ordering')
                directory=output.tell()
                tail=world.pack_arc_footer(rows,names,directory)
                need(directory+len(tail)<=world.ARC_LIMIT,'dataset directory archive limit')
                output.write(tail)
                output.seek(0)
                output.write(struct.pack('<I',directory))
            final=[(g,rows if g=='Datasets' else rr) for g,rr in final_groups]
            if changed:
                with temporary.open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as check:
                    world.parse_arc_footer(check,rows)
                    need(all(check[at:min(end,at+(8<<20))]==src[at:min(end,at+(8<<20))]
                             for at in range(4,end,8<<20)), 'original dataset payload region changed')
                    for key in rows:
                        decode(record(check,rows,key),'<',dict(final),key)
                    digest=world.hash256(check)
            else:
                digest=world.hash256(src)
        if changed:
            temporary.replace(current)
        return final, {'datasets_refreshed':len(changed),
                       'embedded_replacements':dict(counts),
                       'sha256':digest}
    finally:
        if temporary.exists():
            temporary.unlink()
