#!/usr/bin/env python3
"""Rank missing destruction model authorities, never authorize archive/runtime use."""
import argparse
import hashlib
import json
import struct
from collections import Counter, defaultdict
from pathlib import Path

STAGE_SHA = '8ae4d7b0cde9bb73f949f5c4f85dbca1436ff55152c628e0047211256126d538'
OWNER_GENERATIONS = {
    '00ad4236012d539ac34c9b30645b45e8b9a0b673e91e061c1360c4117a70eab3': (750, 3043, 413),
    '42da72a7be1f2d3159b265cd60c5439b2bc121821de8b71e0e1196162968dee2': (812, 3302, 360),
}
GEO_SHA = 'ea23cbad5b91f9c687db793d91beabb5cbb252cd3f79ea97f090f358fff55b92'
WIRE_SHA = 'ea924a650020c22097dd3ae6341af7052f6500a53f30245bfea770bac95b36b5'
MESHLESS = {0x0315e6be, 0x0ed05368, 0x6acac987, 0xf6877c6a}


def need(ok, reason):
    if not ok:
        raise ValueError(reason)


def pinned(path, digest):
    data = path.read_bytes()
    need(hashlib.sha256(data).hexdigest() == digest, 'input SHA-256: ' + str(path))
    return data


def decode(stages, owners, *, allow_historical=False):
    need(len(stages) == 24 + 818*80 + 1709*64 and
         stages[:24] == b'HSM3BST1' + struct.pack('<4I', 1, 818, 1709, 0), 'stage header')
    gen = OWNER_GENERATIONS.get(hashlib.sha256(owners).hexdigest())
    need(gen is not None, 'unknown owner generation')
    model_count, mesh_count, generation = gen
    need(generation == 360 or allow_historical,
         'historical owner generation; recover latest bank instead of repeating old work')
    need(len(owners) == 24 + model_count*76 + mesh_count*56 and
         owners[:24] == b'HSM3AOW1' + struct.pack('<4I', 1, model_count, mesh_count, 0), 'owner header')
    identities = {}
    for i in range(model_count):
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


def classify(graph, known, stages, geometry, wire):
    """Exact catalog join; signatures describe requirements, not compatibility."""
    need(len(geometry) == 24+17143*184 and geometry[:24] == b'HSM3GIX1'+struct.pack('<IIQ', 1, 17143, 198593434), 'geometry header')
    need(wire[:16] == b'HSM3WIR2'+struct.pack('<II', 2, 11622), 'material header')
    materials, at = {}, 16
    while at < len(wire):
        need(len(wire)-at >= 40, 'material row extent')
        model, surface, cls, effect, key, _, _, _, n, _ = struct.unpack_from('<10I', wire, at)
        need((model, surface) not in materials and n <= (len(wire)-at-40)//36, 'material extent/identity')
        materials[model, surface] = (cls, effect, key)
        at += 40+36*n
    need(at == len(wire) and len(materials) == 11622, 'material census')
    source = {}
    for j in range(1709):
        p = 24+818*80+j*64
        _, model, _, _, _, _, first, count = struct.unpack_from('<8I', stages, p)
        if model:
            value = (first, count, stages[p+32:p+64])
            need(source.setdefault(model, value) == value, 'stage geometry identity')
    families, by_model = defaultdict(list), {}
    for model in sorted(set().union(*graph.values())-known):
        first, count, digest = source[model]
        need(count and first+count <= 17143, 'source geometry extent')
        signature, meshes = set(), []
        for i in range(first, first+count):
            p = 24+i*184
            m, group, mesh, surf, cls, _, verts, indices, stride, attrs, _, palette = struct.unpack_from('<12I', geometry, p)
            need(m == model and geometry[p+56:p+88] == digest, 'geometry source identity')
            material = materials.get((m, surf))
            need(material is not None and material[0] == cls, 'geometry material identity')
            route = (cls, material[1], stride, attrs, bool(palette))
            signature.add(route)
            meshes.append((verts, indices, palette))
        signature = tuple(sorted(signature))
        families[signature].append(model)
        by_model[model] = (signature, meshes)
    impact = rank(graph, known)
    priority = {int(x['model'], 16): x['last_missing_model_for'] for x in impact['candidates']}
    rows = []
    for sig, models in families.items():
        rows.append({'models': [f'{m:08x}' for m in models], 'model_count': len(models),
                     'single_missing_chains': sum(priority[m] for m in models),
                     'mesh_count': sum(len(by_model[m][1]) for m in models),
                     'palette_meshes': sum(p != 0 for m in models for _, _, p in by_model[m][1]),
                     'signature': [[f'{c:08x}', f'{e:08x}', st, a, sk] for c,e,st,a,sk in sig]})
    rows.sort(key=lambda r: (-r['single_missing_chains'], -r['model_count'], r['signature']))
    return rows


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
    p.add_argument('--geometry', type=Path)
    p.add_argument('--wire', type=Path)
    p.add_argument('--allow-historical', action='store_true', help='explicit defect investigation only; not current progress')
    p.add_argument('--self-test', action='store_true')
    a = p.parse_args()
    if a.self_test:
        self_test()
        return
    if not a.stages or not a.owners:
        p.error('--stages and --owners are required')
    if bool(a.geometry) != bool(a.wire):
        p.error('--geometry and --wire must be provided together')
    stages, owners = pinned(a.stages, STAGE_SHA), a.owners.read_bytes()
    graph, known = decode(stages, owners, allow_historical=a.allow_historical)
    result = rank(graph, known)
    result['owner_sha256'] = hashlib.sha256(owners).hexdigest()
    result['owner_models'] = OWNER_GENERATIONS[result['owner_sha256']][0]
    result['owner_generation'] = OWNER_GENERATIONS[result['owner_sha256']][2]
    if a.geometry:
        result['material_geometry_families'] = classify(graph, known, stages, pinned(a.geometry, GEO_SHA), pinned(a.wire, WIRE_SHA))
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
