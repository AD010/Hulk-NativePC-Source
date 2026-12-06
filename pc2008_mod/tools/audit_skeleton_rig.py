#!/usr/bin/env python3
"""Read-only fixture builder for the original PC/USA skeleton rig comparison."""
import argparse
import hashlib
import struct
from pathlib import Path

PINS = (
    '3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a',
    '4b2c6d1c4989744cce4eff39f63343f982a38718e71b7d2dec9b4e4136e24a02',
    'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
    'f6b95d9e66b65b80a3a5bf3f8bd13d2f28739f832ebd0533ab97a46ef0b373ae',
)


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def records(index, arc, endian):
    require(struct.unpack_from(endian+'I', index)[0] == 52, 'index group count')
    offsets = struct.unpack_from(endian+'53I', index, 4)
    require(offsets[0] >= 216 and offsets[-1] <= len(index) and
            all(a <= b for a, b in zip(offsets, offsets[1:])), 'index offsets')
    for a, b, c in zip(offsets[::2], offsets[1::2], offsets[2::2]):
        if index[a:b].split(b'\0')[0] != b'Skeletons':
            continue
        n, = struct.unpack_from(endian+'I', index, b)
        require(c-b == 4+16*n, 'index group extent')
        ids = struct.unpack_from(endian+f'{n}I', index, b+4)
        require(len(set(ids)) == n, 'duplicate IDs')
        rows = dict(zip(ids, struct.iter_unpack(endian+'III', index[b+4+4*n:c])))
        end = int.from_bytes(arc[:4], 'little')
        require(4 <= end <= len(arc), 'archive extent')
        previous = 4
        for off, size, zero in sorted(rows.values()):
            require(not zero and size and previous <= off <= end-size, 'record extent')
            previous = off+size
        require(previous == end, 'archive final record')
        return {k: arc[o:o+s] for k, (o, s, _) in rows.items()}
    raise ValueError('missing skeleton group')


def build(paths):
    data = [Path(p).read_bytes() for p in paths]
    require(tuple(hashlib.sha256(b).hexdigest() for b in data) == PINS, 'original generation identity')
    pc, xb = records(*data[:2], '<'), records(*data[2:], '>')
    require((len(pc), len(xb), len(pc.keys() & xb.keys())) == (100,119,97), 'skeleton corpus drift')
    out = bytearray(struct.pack('<8sII', b'RIGFIX01', len(pc), len(xb)))
    for rows in (pc, xb):
        for key, raw in sorted(rows.items()):
            out += struct.pack('<II', key, len(raw)) + hashlib.sha256(raw).digest() + raw
    return bytes(out)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for name in ('pc_index','pc_arc','xb_index','xb_arc','out'):
        p.add_argument('--'+name.replace('_','-'), type=Path, required=True)
    a = p.parse_args()
    data = build((a.pc_index,a.pc_arc,a.xb_index,a.xb_arc))
    with a.out.open('xb') as f:
        f.write(data)
    print(len(data), hashlib.sha256(data).hexdigest())
