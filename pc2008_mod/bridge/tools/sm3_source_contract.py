#!/usr/bin/env python3
"""Extract private SM3 binding contracts from the pinned original EoR bank.
Source register fit is not shader compilation or PC material compatibility.
"""
import argparse
import hashlib
import json
import re
import struct
import tempfile
import zipfile
from collections import Counter, defaultdict
from pathlib import Path

MANIFEST_SHA = 'ec66bc3e7111b22cd56d04a977daa5b90bff0b262df6977d2f8188d7627fc49c'
LIMITS = {'VS': (16, 16, 256, 4), 'PS': (16, 16, 224, 16)}
VERSIONS = {'VS': 0xfffe0300, 'PS': 0xffff0300}


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def bindings(blob, stage):
    flags, virtual, physical, _, ct, _, _, _, _ = struct.unpack_from('>9I', blob)
    require(flags == (0x102a1101 if stage == 'VS' else 0x102a1100) and
            36 <= ct <= virtual-4 and physical > 0 and virtual+physical == len(blob), 'source envelope')
    size, = struct.unpack_from('>I', blob, ct)
    require(28 <= size <= virtual-ct-4, 'CTAB extent')
    table = blob[ct+4:ct+4+size]
    header, _, version, count, offset, _, _ = struct.unpack_from('>7I', table)
    require(header == 28 and version == VERSIONS[stage] and 0 <= count <= 256 and
            (28 <= offset <= size and offset+20*count <= size or count == 0 and offset == 0), 'CTAB header')
    result, occupied, names = [], set(), set()
    for i in range(count):
        name_at, rs, start, slots, reserved, ty, default = struct.unpack_from('>I4H2I', table, offset+20*i)
        require(28 <= name_at < size and 28 <= ty <= size-16 and
                not reserved and 0 <= rs < 4 and 0 < slots <= 256 and
                (not default or 28 <= default < size), 'CTAB field')
        end = table.find(b'\0', name_at)
        require(end > name_at, 'CTAB name extent')
        name = table[name_at:end].decode('ascii')
        require(name not in names and re.fullmatch(r'[A-Za-z_]\w*', name, re.ASCII), 'CTAB name')
        names.add(name)
        cls, typ, rows, cols, elements, members, member_at = struct.unpack_from('>6HI', table, ty)
        require(not members and not member_at and 1 <= rows <= 4 and 1 <= cols <= 4 and elements > 0, 'CTAB shape')
        span = {(rs, reg) for reg in range(start, start+slots)}
        require(not occupied.intersection(span), 'overlapping registers')
        occupied.update(span)
        result.append(dict(name=name, register_set=rs, register=start, registers=slots,
                           parameter_class=cls, parameter_type=typ, rows=rows, columns=cols,
                           elements=elements, default_offset=default,
                           within_sm3_register_limit=start+slots <= LIMITS[stage][rs]))
    return result


def audit(bank):
    names = bank.namelist()
    require(len(names) == len(set(names)), 'duplicate ZIP member')
    manifest = bank.read('manifest.json')
    require(digest(manifest) == MANIFEST_SHA, 'unexpected private manifest generation')
    m = json.loads(manifest)
    effects, groups, shaders = {}, defaultdict(lambda: {'VS': [], 'PS': []}), {}
    for r in m['records']:
        raw = bank.read(r['private_file'])
        require(len(raw) == r['bytes'] and digest(raw) == r['sha256'], 'effect identity')
        effects[r['hash']] = raw
    for r in m['shader_containers']:
        raw = bank.read(r['private_file'])
        key, stage, effect, offset = r['sha256'], r['stage'], r['effect'], r['relative_offset']
        require(len(raw) == r['bytes'] and digest(raw) == key and key not in shaders and
                effects[effect][offset:offset+len(raw)] == raw, 'shader identity or original owner')
        params = bindings(raw, stage)
        shaders[key] = dict(stage=stage, profile=stage.lower()+'_3_0', effect=effect,
                            source_offset=offset, bindings=params)
        groups[effect][stage].append((offset, key))
    pairs = []
    ledger = bytearray(b'HEORMAT2'+struct.pack('<II', 2597, 2))
    for effect, stages in sorted(groups.items()):
        vs, ps = sorted(stages['VS']), sorted(stages['PS'])
        require(len(vs) == len(ps) and vs and vs[-1][0] < ps[0][0], 'source stage grouping')
        for ordinal, ((_, v), (_, p)) in enumerate(zip(vs, ps)):
            ledger.extend(struct.pack('<II', effect, ordinal)+bytes.fromhex(v)+bytes.fromhex(p))
            pairs.append(dict(effect=effect, ordinal=ordinal, vs=v, ps=p))
    require(len(effects) == 233 and len(shaders) == 5194 and len(pairs) == 2597 and
            ledger == bank.read('HEORMAT2.bin'), 'original pair ledger mismatch')
    maxima, types, blockers = {}, Counter(), Counter()
    for shader in shaders.values():
        stage = shader['stage']
        for b in shader['bindings']:
            rs, typ = b['register_set'], b['parameter_type']
            label = f'{stage}:{rs}'
            maxima[label] = max(maxima.get(label, 0), b['register']+b['registers'])
            types[f'{stage}:{rs}:{typ}'] += 1
            if not b['within_sm3_register_limit']:
                blockers['register_limit'] += 1
            if rs == 2 and typ == 1:
                blockers['bool_in_float_register'] += 1
            if stage == 'VS' and rs == 3:
                blockers['vertex_texture_format_and_lod'] += 1
    return dict(format='HulkPC-SM3-source-contract-v1', source_manifest_sha256=MANIFEST_SHA,
                effects=len(effects), effects_with_shaders=len(groups), pairs=pairs, shaders=shaders,
                register_end_exclusive=maxima, declaration_types=dict(types),
                special_lowering=dict(blockers), compiled_d3d9=0, runtime_verified=False)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--bank', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    a = p.parse_args()
    out, repo = a.out.resolve(), Path(__file__).resolve().parents[3]
    require(out != repo and repo not in out.parents and out != a.bank.resolve(), 'private output path')
    with zipfile.ZipFile(a.bank) as bank:
        report = audit(bank)
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent, prefix='.sm3-contract-') as temp:
        path = Path(temp)/'contract.json'
        path.write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
        path.replace(out)
    print(len(report['shaders']), 'source contracts;', len(report['pairs']), 'source pairs; zero compiled shaders claimed')


if __name__ == '__main__':
    main()
