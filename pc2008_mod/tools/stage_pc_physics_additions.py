#!/usr/bin/env python3
"""Prepare a private append-only original PC physics archive generation.

Requires the authenticated original PC and Xbox files and the two existing
corpus codecs. Never overrides a shared ID or publishes game data to Git.
Output is a category-4 experimental sidecar, NOT a validated gameplay mod.
"""
import argparse
import json
from pathlib import Path
import struct
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'bridge' / 'tools'))
import build_hulk_pc_bridge as world
import audit_pc_world_witnesses as evidence
import havok_codec
import mopp_codec


def append_group(original, archive, additions):
    """Only validated converter outputs may enter additions (ID, name, bytes)."""
    directory, names = world.parse_arc_footer(archive, original)
    rows = dict(original)
    result = bytearray(archive[:directory])
    for key, name, payload in additions:
        if key in rows or not key or not payload or len(payload) > 4 << 20:
            raise ValueError('invalid or duplicate new physics record')
        if not name or evidence.crc(name) != key:
            raise ValueError('physics resource identity mismatch')
        if len(result) + len(payload) > world.ARC_LIMIT:
            raise ValueError('physics archive exceeds runtime bound')
        rows[key] = (len(result), len(payload), 0)
        names[key] = (name, b'\0' * 8)
        result.extend(payload)
    if len(rows) == len(original):
        raise ValueError('no new physics resources')
    end = len(result)
    footer = world.pack_arc_footer(rows, names, end)
    if len(footer) > world.FOOTER_LIMIT or end + len(footer) > world.ARC_LIMIT:
        raise ValueError('physics directory exceeds runtime bound')
    result.extend(footer)
    struct.pack_into('<I', result, 0, end)
    world.parse_arc_footer(result, rows)
    if result[4:directory] != archive[4:directory] or any(rows[k] != v for k, v in original.items()):
        raise ValueError('original PC physics changed')
    return rows, bytes(result)


def prepare(exe, pc_index, pc_havoks, pc_mopps, xbox_index, xbox_havoks, xbox_mopps, out):
    # Load validates the complete original index and archive hashes in both codecs.
    exe_bytes = exe.read_bytes()
    original_index = pc_index.read_bytes()
    if world.hash256(original_index) != world.SHA256_PC_INDEX:
        raise ValueError('wrong PC index')
    groups = world.parse_index(original_index)
    result = dict(groups)
    report = {}
    outputs = {}
    for group, filename, codec, pc_arc, xb_arc in (
        ('Havoks', 'HAVOKS.ARC', havok_codec, pc_havoks, xbox_havoks),
        ('HavokMopps', 'HAVOKMOP.ARC', mopp_codec, pc_mopps, xbox_mopps),
    ):
        native, old = codec.load(pc_index, pc_arc, '<')
        console, raw = codec.load(xbox_index, xb_arc, '>')
        if native != result[group]:
            raise ValueError('original physics index mismatch')
        reflection = codec.Reflection(exe_bytes)
        signatures = {} if codec is havok_codec else None
        for key in native:
            record = evidence.record(old, native, key)
            converted, names, _ = codec.convert(record, key, '<', '>', reflection, signatures if codec is mopp_codec else None)
            back, _, _ = codec.convert(converted, key, '>', '<', reflection, names)
            if back != record:
                raise ValueError('PC physics roundtrip failed')
            if codec is havok_codec:
                for name, signature in names.items():
                    if signatures.get(name, signature) != signature:
                        raise ValueError('PC class signature drift')
                    signatures[name] = signature
            elif signatures is None:
                signatures = names
        additions = []
        for key in sorted(console.keys() - native.keys()):
            source = evidence.record(raw, console, key)
            payload, names, _ = codec.convert(source, key, '>', '<', reflection, signatures)
            back, _, _ = codec.convert(payload, key, '<', '>', reflection, names)
            if back != source:
                raise ValueError('Xbox physics roundtrip failed')
            start = 6 if codec is havok_codec else 0
            stop = payload.index(b'\0', start)
            additions.append((key, payload[start:stop], payload))
        result[group], outputs[filename] = append_group(native, old, additions)
        report[group] = {'original': len(native), 'added': len(additions),
                         'shared_untouched': len(native.keys() & console.keys()),
                         'sha256': world.hash256(outputs[filename])}
    packed = world.pack_index([(name, result[name]) for name, _ in groups])
    if dict(world.parse_index(packed)) != result:
        raise ValueError('combined physics index roundtrip')
    if (report['Havoks']['added'], report['HavokMopps']['added']) != (1261, 898):
        raise ValueError('authenticated physics resource count drift')
    out = out.resolve()
    repo = Path(__file__).resolve().parents[2]
    if out.exists() or out == repo or repo in out.parents:
        raise ValueError('choose new private output outside repository')
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.physics-', dir=out.parent) as tmp:
        stage = Path(tmp) / 'HulkBridge'
        data = stage / 'Data'
        data.mkdir(parents=True)
        for name, payload in outputs.items():
            (data / name).write_bytes(payload)
        (data / 'index.ind').write_bytes(packed)
        (stage / 'HulkBridge.map').write_bytes(b'HULKBRIDGE-PC-physics-v1\nindex.ind\nHAVOKS.ARC\nHAVOKMOP.ARC\n')
        (stage / 'physics_report.json').write_text(json.dumps({
            'groups': report, 'index_sha256': world.hash256(packed),
            'live_game_verified': False, 'object_dependencies_restored': False,
            'installation_approved': False}, indent=2) + '\n', encoding='utf-8')
        if out.exists():
            raise ValueError('output already exists')
        stage.rename(out)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('exe', 'pc-index', 'pc-havoks', 'pc-mopps', 'xbox-index', 'xbox-havoks', 'xbox-mopps', 'out'):
        parser.add_argument('--' + name, type=Path, required=True)
    a = parser.parse_args()
    print(json.dumps(prepare(a.exe, a.pc_index, a.pc_havoks, a.pc_mopps, a.xbox_index, a.xbox_havoks, a.xbox_mopps, a.out), indent=2))


if __name__ == '__main__':
    main()
