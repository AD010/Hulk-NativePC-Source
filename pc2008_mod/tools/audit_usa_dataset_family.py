"""Strict, read-only audit of the pinned USA Xbox DATASETS/ANIMATIO/QUICKDAT family."""
import argparse
import hashlib
import mmap
import sys
from pathlib import Path

from xbox_dataset_slots import decode_slot
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'ci'))
from audit_hulk_pc_x360_ui_assets import parse_index

USA_INDEX = 'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d'
USA_DATASETS = '4ee64338b1623a5011791573ebab119238517f117c5be86136369a7257dfcede'


def audit(index_path, dataset_path, animation_path, quickdata_path):
    raw = index_path.read_bytes()
    if hashlib.sha256(raw).hexdigest() != USA_INDEX:
        raise ValueError('Not the pinned USA IND; do not compensate for wrong index bounds')
    parsed = parse_index(raw)
    if parsed['endianness'] != 'big':
        raise ValueError('Not an Xbox index')
    index = {name.lower(): {int(row['hash'], 16):
             (row['offset'], row['size'], row['reserved']) for row in records}
             for name, records in parsed['groups'].items()}
    embedded = {'animations': {}, 'quickdatas': {}}
    total = 0
    rows = sorted(index['datasets'].items(), key=lambda item: item[1][0])
    with dataset_path.open('rb') as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as data:
        if hashlib.sha256(data).hexdigest() != USA_DATASETS:
            raise ValueError('Not the verified USA DATASETS.ARC generation')
        for i, (key, (offset, size, reserved)) in enumerate(rows):
            boundary = rows[i+1][1][0] if i+1 < len(rows) else len(data)
            end = offset + size
            if reserved or not 4 <= offset < end <= boundary <= len(data):
                raise ValueError(f'Invalid USA dataset bounds {key:08X}')
            _, groups, issues = decode_slot(data[offset:end], b'', index, key)
            if issues['extended_bytes'] or issues['padding_bytes'] or issues['size_differences']:
                raise ValueError(f'Non-strict USA dataset {key:08X}: {issues}')
            total += sum(map(len, groups.values()))
            for group, seen in embedded.items():
                for rid, payload in groups.get(group, {}).items():
                    digest = hashlib.sha256(payload).digest()
                    if seen.setdefault(rid, digest) != digest:
                        raise ValueError(f'Conflicting embedded {group} {rid:08X}')
    print(f'DATASETS: {len(rows)} records, {total} embedded; strict bounds')
    for group, path in [('animations', animation_path), ('quickdatas', quickdata_path)]:
        seen = embedded[group]
        with path.open('rb') as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as data:
            for rid, (offset, size, reserved) in index[group].items():
                if reserved or not 4 <= offset < offset+size <= len(data):
                    raise ValueError(f'Invalid standalone {group} bounds {rid:08X}')
                if rid in seen and hashlib.sha256(data[offset:offset+size]).digest() != seen[rid]:
                    raise ValueError(f'Wrong standalone {group} generation {rid:08X}')
            print(f'{path.name}: {len(seen)}/{len(seen)} embedded witnesses agree; '
                  f'{len(index[group])-len(seen)} without embedded witnesses; '
                  f'SHA256={hashlib.sha256(data).hexdigest()}')
    return len(rows), total


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('index', 'datasets', 'animations', 'quickdata'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    audit(args.index, args.datasets, args.animations, args.quickdata)


if __name__ == '__main__':
    main()
