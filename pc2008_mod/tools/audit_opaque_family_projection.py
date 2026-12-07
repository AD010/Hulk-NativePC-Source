#!/usr/bin/env python3
"""Audit the existing legacy 32->48-byte projection on a pinned frontier.

No material selection, archive installation, or source shader parity claim.
"""
import argparse
import hashlib
import json
import struct
import sys
from collections import Counter
from pathlib import Path

from audit_model_frontier import (STAGE_SHA, GEO_SHA, WIRE_SHA, pinned,
                                  need, decode, classify)

HELPER_SHA = 'd80df9859c6c0feb0dc1cd7ee9cdefe014af2d55ec416713bd76145e34ce5a4f'
INDEX_SHA = 'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
MODELS_SHA = 'dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c'
DECL = bytes.fromhex('0200000c10060010100300142e05001c00050100')
OPS = (('position', 0, 0, 12), ('reverse', 12, 16, 4),
       ('half', 16, 20, 16), ('ones', 32, 0, 16))
SIGNATURE = [['4d82b383', '37363679', 64, 5, False]]


def audit(helper, index, models, stages, owners, geometry, wire, allow_historical=False):
    pinned(helper, HELPER_SHA)
    sys.path.insert(0, str(helper.resolve().parent))
    import reproduce_181 as r
    need(Path(r.__file__).resolve() == helper.resolve(), 'helper import identity')
    stages, owners = pinned(stages, STAGE_SHA), owners.read_bytes()
    graph, known = decode(stages, owners, allow_historical=allow_historical)
    family = [f for f in classify(graph, known, stages, pinned(geometry, GEO_SHA),
                                  pinned(wire, WIRE_SHA)) if f['signature'] == SIGNATURE]
    need(len(family) == 1, 'family identity')
    group = r.groups(pinned(index, INDEX_SHA), '>')
    raw = pinned(models, MODELS_SHA)
    r.xbfooter(raw, group['Models'])
    stats, collision, rows = Counter(), Counter(), []
    for model in map(lambda m: int(m, 16), family[0]['models']):
        source = r.rec(raw, group['Models'], model)
        name, _, at, materials = r.surfaces(source, model, '>', group['Textures'])
        end, groups = r.meshes(source, at, '>', materials)
        footer, counters = r.footerconvert(source[end:], '>', '<')
        need(r.footerconvert(footer, '<', '>') == (source[end:], counters), 'footer inverse')
        collision.update(counters)
        count = Counter()
        digest = hashlib.sha256()
        for g in groups:
            for m in g[3]:
                need(m[2] == 32 and m[1] == DECL and not m[7] and
                     materials[m[0]]['class_id'] == 0x4d82b383, 'source declaration')
                native = r.vertices(source, m, 48, OPS)
                need(len(native) == 48*m[3], 'projected extent')
                for i in range(m[3]):
                    p, d = m[6]+i*32, i*48
                    expected = (struct.pack('<3I', *struct.unpack_from('>3I', source, p)) +
                                source[p+16:p+20][::-1] +
                                struct.pack('<4f', *struct.unpack_from('>4e', source, p+20)) +
                                struct.pack('<4f', 1, 1, 1, 1))
                    need(native[d:d+48] == expected, 'independent vertex lane readback')
                digest.update(struct.pack('<I', len(native)))
                digest.update(native)
                count.update(meshes=1, vertices=m[3], indices=m[4])
        stats.update(count)
        rows.append({'model': f'{model:08x}', 'source_sha256': r.sha(source),
                     'projection_sha256': digest.hexdigest(), 'footer_sha256': r.sha(footer),
                     'counts': dict(count)})
    need(stats['meshes'] == family[0]['mesh_count'], 'mesh census')
    return {'owner_sha256': r.sha(owners), 'models': len(rows), 'counts': dict(stats),
            'collision': dict(collision), 'rows': rows, 'material_selected': False,
            'archive_verified': False, 'runtime_verified': False}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('helper', 'index', 'models', 'stages', 'owners', 'geometry', 'wire'):
        p.add_argument('--'+name, type=Path, required=True)
    p.add_argument('--allow-historical', action='store_true', help='explicit defect investigation only; not current progress')
    a = p.parse_args()
    print(json.dumps(audit(**vars(a)), indent=2))


if __name__ == '__main__':
    main()
