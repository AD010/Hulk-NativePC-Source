#!/usr/bin/env python3
"""Read-only verification of PC DATASETS embedded texture copies against a D026 map.
Accepts the user's Toolkit JSON or the original Toolkit ZIP; never executes it.
An audit of staged files is not proof of runtime substitution.
"""
import argparse
import collections
import hashlib
import json
import mmap
import struct
import zipfile
import zlib
from pathlib import Path

MAP_NAME = b'hulk_toolkit\\data\\HULK_DATASETS_TXFL_DISCOVERY_R1.json'
MAGIC = b'MEI\x0c\x0b\x0a\x0b\x0e'

def require(ok, reason):
    if not ok:
        raise ValueError(reason)

def toolkit_map(path):
    if path.suffix.lower() == '.json':
        require(path.stat().st_size <= 8 << 20, 'map size')
        return json.loads(path.read_bytes())
    with zipfile.ZipFile(path) as z:
        entry = z.getinfo('Hulk Toolkit.exe')
        require(entry.file_size <= 64 << 20, 'toolkit size')
        b = z.read(entry)
    cookie = b.rfind(MAGIC)
    require(cookie >= 0 and cookie + 88 == len(b), 'CArchive cookie')
    _, size, toc, toc_size, _, _ = struct.unpack_from('!8sIIII64s', b, cookie)
    base = len(b) - size
    pos, end = base + toc, base + toc + toc_size
    require(0 <= base <= pos <= end == cookie, 'CArchive bounds')
    found = None
    while pos < end:
        require(pos + 18 <= end, 'CArchive entry header')
        n, offset, packed, plain, flag, _ = struct.unpack_from('!IIIIBc', b, pos)
        require(n >= 19 and pos + n <= end and base + offset + packed <= base + toc, 'CArchive entry extent')
        name = b[pos+18:pos+n].split(b'\0', 1)[0]
        if name == MAP_NAME:
            require(found is None and plain <= 8 << 20 and flag in (0, 1), 'map record')
            raw = b[base+offset:base+offset+packed]
            if flag:
                decoder = zlib.decompressobj()
                raw = decoder.decompress(raw, plain + 1)
                require(decoder.eof and not decoder.unused_data and not decoder.unconsumed_tail, 'compressed map extent')
            require(len(raw) == plain, 'map length')
            found = json.loads(raw)
        pos += n
    require(found is not None, 'map missing')
    return found

def directory(data, expected_count):
    require(len(data) >= 8, 'ARC header')
    toc, = struct.unpack_from('<I', data)
    require(4 <= toc <= len(data)-4, 'ARC directory')
    n, = struct.unpack_from('<I', data, toc)
    require(n == expected_count and 0 < n <= 100000 and n*21 <= len(data)-toc-4, 'ARC count')
    pos = toc+4
    out = {}
    for ordinal in range(n):
        require(pos+12 <= len(data), 'entry header')
        key, offset, size = struct.unpack_from('<III', data, pos)
        stop = data.find(b'\0', pos+12, min(pos+12+1024, len(data)))
        require(stop > pos+12 and stop+9 <= len(data), 'entry name')
        name = data[pos+12:stop].decode('ascii')
        require(name not in out and 4 <= offset <= toc and size <= toc-offset, 'entry extent or duplicate')
        out[name] = (key, offset, size, ordinal)
        pos = stop+9
    return out

def verify_catalog(m, dataset, textures, *, revalidate=False):
    for label, data in [('dataset', dataset), ('textures', textures)]:
        require(len(data) == m[label+'_file_bytes'], label+' source size')
        if not revalidate:
            require(hashlib.sha256(data).hexdigest() == m[label+'_sha256'], label+' source identity')
    parents = directory(dataset, m['dataset_directory_entries'])
    standalone = directory(textures, m['textures_directory_entries'])
    copies = collections.defaultdict(list)
    intervals = []
    for row in m['entries']:
        require(row['full_txfl_equal'] is True and row['parent_bounds_valid'] is True, 'unverified map record')
        name, at, size = row['name'], row['dataset_offset'], row['txfl_size']
        key, src, length, ordinal = standalone[name]
        _, parent, extent, _ = parents[row['parent_name']]
        require(key == zlib.crc32(name.upper().encode('ascii')), 'texture identity')
        require(src == row['standalone_offset'] and length == size and ordinal == row['standalone_ordinal'], 'standalone directory mismatch')
        require(parent == row['parent_offset'] and at == parent+row['relative_offset'] and parent <= at and 0 < size <= parent+extent-at, 'embedded extent')
        require(textures[src:src+4] == b'TXFL' and dataset[at:at+size] == textures[src:src+size], 'embedded TXFL differs')
        intervals.append((at, at+size))
        copies[key].append(row)
    intervals.sort()
    require(all(a[1] <= b[0] for a,b in zip(intervals,intervals[1:])), 'overlapping TXFL copies')
    require(len(intervals) == m['exact_match_instances'] and len(copies) == m['distinct_matched_texture_names'], 'map census')
    require(set(copies) == {v[0] for v in standalone.values()}, 'incomplete texture coverage')
    # A different archive identity may be used only in the explicit
    # read-only revalidation mode, after every exact byte/owner check
    # above AND a complete scan for omitted embedded TXFL markers.
    if revalidate:
        cursor = 0
        for at, _ in intervals:
            require(dataset.find(b'TXFL', cursor) == at, 'missing or extra TXFL marker')
            cursor = at+4
        require(dataset.find(b'TXFL', cursor) == -1, 'extra TXFL marker')
    return copies

def audit_staged(copies, world, dataset):
    manifest = json.loads(world.read_bytes())
    require(manifest['format'] == 'HulkBridgePC-world-v1' and manifest['platform'] == 'PC_D3D9', 'manifest identity')
    root = world.resolve().parent
    result, seen = [], set()
    for rec in manifest['groups']['Textures']:
        key = rec['resource_hash']
        require(key not in seen, 'duplicate staged texture')
        seen.add(key)
        p = (root / rec['pc_payload_path']).resolve()
        require(p.is_relative_to(root) and p.is_file(), 'payload path')
        raw = p.read_bytes()
        require(hashlib.sha256(raw).hexdigest() == rec['sha256'] and raw[:4] == b'TXFL', 'staged payload identity')
        rows = copies.get(key, [])
        differing = sum(dataset[r['dataset_offset']:r['dataset_offset']+r['txfl_size']] != raw for r in rows)
        result.append({'resource_hash': f'{key:08X}', 'embedded_copies': len(rows), 'different_from_staged_txfl': differing,
                       'runtime_dds_declared': bool(rec.get('runtime_dds_path')), 'runtime_replacement_verified': False})
    return result

def main():
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('toolkit', 'dataset', 'textures'):
        p.add_argument(name, type=Path)
    p.add_argument('--world', type=Path)
    p.add_argument('--revalidate-map', action='store_true', help='Require full byte and marker census even for a different source hash; no archive writes')
    a = p.parse_args()
    m = toolkit_map(a.toolkit)
    with a.dataset.open('rb') as d, a.textures.open('rb') as t, mmap.mmap(d.fileno(), 0, access=mmap.ACCESS_READ) as ds, mmap.mmap(t.fileno(), 0, access=mmap.ACCESS_READ) as tx:
        copies = verify_catalog(m, ds, tx, revalidate=a.revalidate_map)
        actual = {'dataset': hashlib.sha256(ds).hexdigest(), 'textures': hashlib.sha256(tx).hexdigest()}
        report = {'verified_source_texture_ids': len(copies), 'verified_embedded_copies': sum(map(len,copies.values())),
                  'source_sha256': actual, 'toolkit_source_sha256_matches': all(actual[k] == m[k+'_sha256'] for k in actual),
                  'complete_marker_scan': a.revalidate_map, 'live_game_verified': False}
        if a.world:
            report['staged'] = audit_staged(copies, a.world, ds)
        print(json.dumps(report, indent=2))

if __name__ == '__main__':
    main()
