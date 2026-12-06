#!/usr/bin/env python3
"""Read-only audit of explicit BreakableData skeleton-to-stage mesh routes.

A bounded palette is not proof of a live rig. Zero-skeleton routes must not
be admitted as skeletal animation, even when a mesh has palette entries.
"""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
from pathlib import Path
import struct

from audit_skeleton_rig import records, require

PINS = (
    'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
    '0fc4d0354772c0430a410d6d4ca242c5a9cd7dc4a33dcf9dad677ae820f2acbb',
    'f6b95d9e66b65b80a3a5bf3f8bd13d2f28739f832ebd0533ab97a46ef0b373ae',
    'ea23cbad5b91f9c687db793d91beabb5cbb252cd3f79ea97f090f358fff55b92',
    '6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233',
)
ROOT = b'&bruceclasslib_BruceBreakableData'
STAGE = b'&bruceclasslib_BruceBreakableStage'
BRANCHES = (
    (0x426d59, 0x426db6, '0ee1ba71740d38051f18fa9e0d9b83279082330afe03dbabd6ef644a27d6863b'),
    (0x426e27, 0x426ef0, 'b2a84cb66ff01911ba53de34a0dffe1ad362fc5cab87a2eba3db3faa9abbfceb'),
    (0x621270, 0x6212ae, '70d71372941ee264a2c5871f5c2e34f6bfaf131db68eb0889211d4b00c90fdd8'),
    (0x5b2a62, 0x5b2a99, '0dade87da7a0f06a14188ad9d5012e2432e83f997177d8ea4eb68246747d163f'),
)


def sha(raw):
    return hashlib.sha256(raw).hexdigest()


def index_group(index, name):
    require(len(index) >= 216 and struct.unpack_from('>I', index)[0] == 52, 'index header')
    offsets = struct.unpack_from('>53I', index, 4)
    require(offsets[0] >= 216 and offsets[-1] <= len(index) and
            all(a <= b for a, b in zip(offsets, offsets[1:])), 'index offsets')
    for a, b, c in zip(offsets[::2], offsets[1::2], offsets[2::2]):
        if index[a:b].split(b'\0')[0] != name:
            continue
        require(c-b >= 4, 'index group extent')
        count, = struct.unpack_from('>I', index, b)
        require(c-b == 4+16*count, 'index group extent')
        ids = struct.unpack_from(f'>{count}I', index, b+4)
        require(len(set(ids)) == count, 'duplicate resource ID')
        return dict(zip(ids, struct.iter_unpack('>III', index[b+4+4*count:c])))
    raise ValueError('missing index group')


def stage_routes(raw):
    """Select exact typed root/stage fixups; no inference from model names."""
    if len(raw) < 84:
        return None
    h = struct.unpack_from('>10I', raw)
    a, n = h[6:8]
    if not (h[:2] == (72, 72) and h[3] == (72+h[2]+3)&~3 and
            h[3]+h[4] == len(raw) and not any(raw[72+h[2]:h[3]]) and
            h[5] == h[8] == h[9] == 0 and a%4 == 0 and n%8 == 0 and a+n <= h[2]):
        return None
    d = raw[72:72+h[2]]
    fix = {}
    for source, target in struct.iter_unpack('>II', d[a:a+n]):
        if source%4 or source+4 > a or source in fix or not a+n <= target < len(d):
            return None
        stop = d.find(b'\0', target)
        if stop <= target:
            return None
        fix[source] = d[target:stop]
    if fix.get(0) != ROOT:
        return None
    require(a >= 60 and d[:4] == bytes(4), 'root extent')
    def u(pos):
        require(0 <= pos <= a-4, 'typed field extent')
        return struct.unpack_from('>I', d, pos)[0]
    rig, stage = u(44), u(56)
    require(not stage or (stage%4 == 0 and 64 <= stage <= a), 'stage pointer')
    count = u(stage-4) if stage else 0
    require(count <= 10000 and stage+92*count <= a and bool(count) == bool(stage), 'stage array extent')
    starts = list(range(stage, stage+92*count, 92))
    require(set(starts) == {p for p, t in fix.items() if t == STAGE}, 'stage fixup ownership')
    require(all(u(p) == 0 for p in starts), 'stage vtable placeholders')
    return rig, [(u(p+44), u(p+48), u(p+60)) for p in starts]


def classify(rig, bones, palette):
    if not palette:
        return 'no_palette'
    if not rig:
        return 'no_explicit_skeleton'
    require(rig in bones, 'unindexed skeleton')
    return 'palette_in_bounds' if max(palette) < bones[rig] else 'palette_out_of_bounds'


def build(index, quickdata, skeleton, geometry, exe):
    require(tuple(map(sha, (index, quickdata, skeleton, geometry, exe))) == PINS, 'original generation identity')
    require(all(sha(exe[a-0x400e00:b-0x400e00]) == h for a,b,h in BRANCHES), 'original x86 route identity')
    qds = index_group(index, b'QuickDatas')
    models = index_group(index, b'Models')
    havoks = index_group(index, b'Havoks')
    end = int.from_bytes(quickdata[:4], 'little')
    previous = 4
    for off, size, reserved in sorted(qds.values()):
        require(not reserved and size and previous <= off <= end-size, 'QD archive extent')
        previous = off+size
    require(previous == end <= len(quickdata), 'QD directory extent')
    bones = {}
    for key, raw in records(index, skeleton, '>').items():
        stop = raw.index(0)
        bones[key], = struct.unpack_from('>I', raw, stop+1)
    require(len(bones) == 119, 'skeleton count')
    require(geometry[:8] == b'HSM3GIX1' and len(geometry) == 24+17143*184 and
            struct.unpack_from('<IIQ', geometry, 8) == (1,17143,198593434), 'geometry identity')
    meshes = defaultdict(list)
    for at in range(24, len(geometry), 184):
        model, group, mesh = struct.unpack_from('<3I', geometry, at)
        count, = struct.unpack_from('<I', geometry, at+44)
        require(model in models and count <= 31, 'mesh identity')
        palette = struct.unpack_from('<32H', geometry, at+120)
        require(len(set(palette[:count])) == count and all(b < 122 for b in palette[:count]) and
                not any(palette[count:]), 'palette extent')
        meshes[model].append((group, mesh, palette[:count]))
    stats = Counter()
    rows = []
    for q, (off,size,_) in sorted(qds.items()):
        data = stage_routes(quickdata[off:off+size])
        if data is None:
            continue
        rig, stages = data
        require(not rig or rig in bones, 'root skeleton identity')
        stats['quickdatas'] += 1
        for i, (model,havok,field60) in enumerate(stages):
            stats['stages'] += 1
            require((not model or model in models) and (not havok or havok in havoks), 'stage owner')
            if not model:
                stats['null_model'] += 1
                continue
            stats['model_stages'] += 1
            if not meshes[model]:
                stats['no_visible_mesh'] += 1
            for group, mesh, palette in meshes[model]:
                if not palette:
                    continue
                route = classify(rig, bones, palette)
                stats[route] += 1
                rows.append(dict(qd=q, stage=i, model=model, havok=havok, skeleton=rig,
                                 field60=field60, group=group, mesh=mesh, palette=palette, route=route))
    require(stats == Counter(quickdatas=818, stages=1709, null_model=54, model_stages=1655,
                            no_visible_mesh=4, no_explicit_skeleton=58, palette_in_bounds=48), 'route corpus drift')
    require(all(r['qd'] == r['model'] == 0x3ec42b8f and not r['field60']
                for r in rows if r['route'] == 'no_explicit_skeleton'), 'zero-rig branch drift')
    return dict(format='HulkPC-breakable-rig-routes-v1', pins=PINS, counts=dict(stats), rows=rows,
                live_rig_verified=False, installation_approved=False)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('index','quickdata','skeleton','geometry','exe','out'):
        p.add_argument('--'+name, type=Path, required=True)
    a = p.parse_args()
    result = build(*(getattr(a,n).read_bytes() for n in ('index','quickdata','skeleton','geometry','exe')))
    with a.out.open('x', encoding='utf-8') as f:
        json.dump(result, f, sort_keys=True, separators=(',', ':')); f.write('\n')
    print(result['counts'])
