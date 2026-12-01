#!/usr/bin/env python3
"""Private geometry conversion for the exact matched Extras quad layout only."""
import argparse
import hashlib
import json
import math
import struct
import zlib
from pathlib import Path

PINS = {
    'pc_index': '3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a',
    'xbox_index': 'ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d',
    'pc_models': '7823900ab4c24a0155726bd28137f6137f227edc212bac8bdbc75d2887a7a94d',
    'xbox_models': 'dca8e25e645da7d855642c6d04aa88db37a0bc051d29478d8b5db621c198188c',
}
PC_DECL = bytes.fromhex('000001000000000000000320000200000c0305001c040a000600000004000000')
XB_DECL = bytes.fromhex('000000000000000001000000000318000200000c2e0500140005010000000600000004')
TOPOLOGY = (3, 1, 0, 2, 1, 3)


def digest(b):
    return hashlib.sha256(b).hexdigest()


def need(ok, reason):
    if not ok:
        raise ValueError(reason)


def groups(d, e):
    n = struct.unpack_from(e+'I', d)[0]
    need(n == 52, 'unexpected index group count')
    offsets = struct.unpack_from(e+'53I', d, 4)
    result = {}
    for a, b, c in zip(offsets[::2], offsets[1::2], offsets[2::2]):
        name = d[a:b].split(b'\0')[0].decode('ascii')
        n = struct.unpack_from(e+'I', d, b)[0]
        need(c-b == 4+16*n and name not in result, 'invalid index group')
        keys = struct.unpack_from(e+str(n)+'I', d, b+4)
        result[name] = {k: struct.unpack_from(e+'III', d, b+4+4*n+12*i)
                        for i, k in enumerate(keys)}
    return result


def record(arc, entry):
    off, size, reserved = entry
    need(not reserved and 4 <= off and 0 < size and off+size <= len(arc), 'invalid ARC extent')
    return arc[off:off+size]


def surface(d, e):
    need(d[:6] == (b'\x01\0\0\0\0\0' if e == '<' else b'\0\x01\0\0\0\0'), 'model tag')
    z = d.index(b'\0', 6, 256)
    name = d[6:z]
    need(name.startswith(b'uimodel_extras_') and d[z+1] == 0 and
         struct.unpack_from(e+'I', d, z+2)[0] == 1, 'not a supported Extras surface')
    at = d.index(b'\0', z+6, z+262)+1
    return name, d[z+6:at], at


def convert(pc, xb, key, pc_textures, xb_textures):
    name, mat, a = surface(pc, '<')
    other, xmat, b = surface(xb, '>')
    need(name == other and mat == xmat and zlib.crc32(name.upper()) == key, 'identity differs')
    p, x = pc[a:], xb[b:]
    need(len(p) == 438 and len(x) == 373 and p[32:36] == b'\x3d\0\0\0' and
         x[32:36] == b'\0\0\0\x1c' and p[144:176] == PC_DECL and x[108:143] == XB_DECL,
         'unknown vertex layout')
    need(struct.unpack_from('<6H', p, 176) == struct.unpack_from('>6H', x, 143) == TOPOLOGY,
         'topology differs')
    tex, = struct.unpack_from('<I', p, 48)
    need(tex == struct.unpack_from('>I', x, 56)[0] and tex in pc_textures and tex in xb_textures,
         'texture identity differs')
    def geometry(raw, endian, bo, vo, stride, dup):
        verts = [struct.unpack_from(endian+'3f', raw, vo+i*stride) for i in range(4)]
        need(all(math.isfinite(v) for pos in verts for v in pos), 'nonfinite positions')
        lo = tuple(min(v[i] for v in verts) for i in range(3))
        hi = tuple(max(v[i] for v in verts) for i in range(3))
        need(lo[0] < hi[0] and lo[1] < hi[1] and lo[2] == hi[2] and
             verts == [(hi[0],hi[1],hi[2]), (hi[0],lo[1],hi[2]), lo, (lo[0],hi[1],hi[2])],
             'not an ordered planar rectangle')
        need(struct.unpack_from(endian+'6f', raw, bo) == lo+hi and
             raw[dup:dup+48] == raw[bo:bo+24]*2, 'bounds differ')
        return verts, lo+hi
    pv, _ = geometry(p, '<', 117, 188, 32, 322)
    xv, bounds = geometry(x, '>', 84, 155, 24, 257)
    if pv == xv:
        return pc, tex
    out = bytearray(pc)
    for i, pos in enumerate(xv):
        struct.pack_into('<3f', out, a+188+32*i, *pos)
    for at in (117, 322, 346):
        struct.pack_into('<6f', out, a+at, *bounds)
    geometry(out[a:], '<', 117, 188, 32, 322)
    return bytes(out), tex


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    for key in PINS:
        ap.add_argument('--'+key.replace('_','-'), type=Path, required=True)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--model', action='append', required=True, type=lambda x: int(x, 0),
                    help='explicit original model ID; repeat for each candidate')
    args = ap.parse_args()
    out = args.out.resolve()
    repo = Path(__file__).resolve().parents[3]
    need(out != repo and repo not in out.parents and not out.exists(), 'use a new private output directory')
    raw = {k: getattr(args, k).read_bytes() for k in PINS}
    for k, v in raw.items():
        need(digest(v) == PINS[k], 'incorrect original '+k)
    p, x = groups(raw['pc_index'], '<'), groups(raw['xbox_index'], '>')
    rows, payloads = [], {}
    for key in sorted(set(args.model)):
        need(key in p['Models'] and key in x['Models'], 'model not shared')
        pc = record(raw['pc_models'], p['Models'][key])
        xb = record(raw['xbox_models'], x['Models'][key])
        converted, tex = convert(pc, xb, key, p['Textures'], x['Textures'])
        if converted == pc:
            continue
        name = f'{key:08x}.bin'
        payloads[name] = converted
        rows.append({'resource_hash': key, 'pc_payload_path': name, 'sha256': digest(converted),
                     'dependencies': [{'group': 'Textures', 'resource_hash': tex}]})
    need(rows, 'no changed supported models')
    out.mkdir(parents=True)
    for name, payload in payloads.items():
        (out/name).write_bytes(payload)
    (out/'world.json').write_text(json.dumps({'format': 'HulkBridgePC-world-v1', 'platform': 'PC_D3D9',
        'groups': {'Models': rows}, 'candidate_only': True, 'live_game_verified': False}, indent=2)+'\n')
    print(len(rows), 'private converted geometry candidates; no installation or visual acceptance')


if __name__ == '__main__':
    main()
