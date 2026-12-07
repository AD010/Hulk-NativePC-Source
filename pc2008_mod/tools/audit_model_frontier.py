#!/usr/bin/env python3
"""Rank missing destruction model authorities, never authorize archive/runtime use."""
import argparse
import hashlib
import json
import struct
from collections import Counter, defaultdict
from pathlib import Path

STAGE_SHA = '8ae4d7b0cde9bb73f949f5c4f85dbca1436ff55152c628e0047211256126d538'
OWNER_SHA = '42da72a7be1f2d3159b265cd60c5439b2bc121821de8b71e0e1196162968dee2'
MESHLESS = {0x0315e6be, 0x0ed05368, 0x6acac987, 0xf6877c6a}


def need(ok, reason):
    if not ok:
        raise ValueError(reason)


def pinned(path, digest):
    data = path.read_bytes()
    need(hashlib.sha256(data).hexdigest() == digest, 'input SHA-256: ' + str(path))
    return data


def decode(stages, owners):
    need(len(stages) == 24 + 818*80 + 1709*64 and
         stages[:24] == b'HSM3BST1' + struct.pack('<4I', 1, 818, 1709, 0), 'stage header')
    need(len(owners) == 24 + 812*76 + 3302*56 and
         owners[:24] == b'HSM3AOW1' + struct.pack('<4I', 1, 812, 3302, 0), 'owner header')
    identities = {}
    for i in range(812):
        p = 24 + i*76
        native, source, count = struct.unpack_from('<3I', owners, p)
        need(native and source and count and source not in identities, 'owner identity')
        identities[source] = (owners[p+12:p+44], count)
    graph, seen, meshless = {}, {}, set()
    next_stage = 0
    for i in range(818):
        qd, first, count, extent = struct.unpack_from('<4I', stages, 24+i*80)
        need(qd and qd not in graph and first == next_stage and count and
             first+count <= 1709, 'QuickData extent')
        models = set()
        for j in range(first, first+count):
            p = 24 + 818*80 + j*64
            off, model, _, _, _, _, first_geo, geo_count = struct.unpack_from('<8I', stages, p)
            digest = stages[p+32:p+64]
            need(off >= 64 and off % 4 == 0 and off+164 <= extent, 'stage extent')
            if not model:
                need(not first_geo and not geo_count and not any(digest), 'null model')
                continue
            need(any(digest) and seen.setdefault(model, (digest, geo_count)) == (digest, geo_count), 'source identity')
            if not geo_count:
                need(not first_geo, 'meshless extent')
                meshless.add(model)
            models.add(model)
        graph[qd] = models
        next_stage += count
    need(next_stage == 1709 and len(seen) == 1564 and meshless == MESHLESS, 'source census')
    need(all(seen.get(k) == v for k, v in identities.items()) and not meshless.intersection(identities), 'owner/source mismatch')
    return graph, set(identities) | meshless


def rank(graph, known):
    missing = {qd: ids-known for qd, ids in graph.items()}
    single, impact = Counter(), defaultdict(set)
    for qd, ids in missing.items():
        for model in ids:
            impact[model].add(qd)
        if len(ids) == 1:
            single[next(iter(ids))] += 1
    candidates = sorted(impact, key=lambda m: (-single[m], -len(impact[m]), m))
    return {'model_authority_only': True, 'runtime_verified': False,
            'chains': len(graph), 'chains_without_missing_model_authority': sum(not v for v in missing.values()),
            'missing_models': len(impact), 'missing_per_chain': dict(sorted(Counter(map(len, missing.values())).items())),
            'candidates': [{'model': f'{m:08x}', 'last_missing_model_for': single[m],
                            'affected_chains': [f'{q:08x}' for q in sorted(impact[m])]} for m in candidates],
            'blocked': {f'{q:08x}': [f'{m:08x}' for m in sorted(ids)] for q, ids in sorted(missing.items()) if ids}}


def self_test():
    result = rank({1: {10, 20}, 2: {20}, 3: {30, 40}, 4: {10}, 5: set()}, {10})
    need(result['chains_without_missing_model_authority'] == 2, 'closed chain count')
    need(result['missing_models'] == 3 and result['missing_per_chain'] == {0: 2, 1: 2, 2: 1}, 'frontier census')
    need(result['candidates'][0] == {'model': '00000014', 'last_missing_model_for': 2,
                                    'affected_chains': ['00000001', '00000002']}, 'priority')
    need([r['model'] for r in result['candidates']] == ['00000014', '0000001e', '00000028'], 'stable tie order')
    need(rank({1: {10}}, {10})['candidates'] == [], 'empty frontier')
    for a, b in [(b'', b''), (b'HSM3BST1', b'HSM3AOW1')]:
        try:
            decode(a, b)
        except ValueError:
            pass
        else:
            raise AssertionError('malformed header accepted')
    print('self-test passed (synthetic frontier and malformed headers)')


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--stages', type=Path)
    p.add_argument('--owners', type=Path)
    p.add_argument('--self-test', action='store_true')
    a = p.parse_args()
    if a.self_test:
        self_test()
        return
    if not a.stages or not a.owners:
        p.error('--stages and --owners are required')
    graph, known = decode(pinned(a.stages, STAGE_SHA), pinned(a.owners, OWNER_SHA))
    print(json.dumps(rank(graph, known), indent=2))


if __name__ == '__main__':
    main()
