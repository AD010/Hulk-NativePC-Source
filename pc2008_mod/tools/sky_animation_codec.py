#!/usr/bin/env python3
"""Exact TimeOfDayAnimation_TC format migration, candidate only (not installable).

Recovered from PC ERAnim reader 0x5e99bd and vector/quaternion readers
0x613ba0/0x614fb0. No game bytes in this source. The matching Xbox skeleton
has not been compared; this tool does not publish a runtime sidecar.
"""
import argparse
import hashlib
import json
import math
import struct
from pathlib import Path

import audit_pc_world_witnesses as evidence

KEY = 0x7e17163e
PC_SHA = 'c154c535eddb4f247725eb40019d1d7917fe927df22b63412fdb0d502ba72609'
XB_SHA = '43fe1a5c2f28b623ce96139536f7a8e656e4be766cf0213aed7a15ecf9685c34'
PC_SKELETON_SHA = 'b919e14e7d4ea828ccf3a2f265c8cb5b6a4261bb019a31a64e66feee48e0899b'
PC_INDEX_SHA = '3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a'
XB_INDEX_SHA = '46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820'


def need(ok, message):
    if not ok:
        raise ValueError(message)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def parse(raw, endian):
    # This is intentionally limited to the exact sky clip's format, not a
    # parser for every ERAnim variant (events and extra tracks may differ).
    need(endian in ('<', '>') and 873 <= len(raw) <= 8192, 'clip extent')
    stop = raw.find(b'\0', 0, 128)
    need(stop == 21 and raw[:stop].lower() == b'timeofdayanimation_tc', 'clip name')
    at = stop + 1
    def read(fmt):
        nonlocal at
        n = struct.calcsize(endian+fmt)
        need(at+n <= len(raw), 'truncated animation field')
        result = struct.unpack_from(endian+fmt, raw, at)
        at += n
        return result
    prefix = read('8I')
    need(prefix == (25, 0, 0, 0, 0, 0, 0, 30), 'unsupported clip header')
    tracks = read('90i')
    bounds = read('6I')
    need(bounds == (0,)*6 and read('I') == (95,), 'unsupported bounds/constants')
    constants = read('95I')
    need(all(math.isfinite(struct.unpack('<f',struct.pack('<I',v))[0]) for v in constants),
         'nonfinite constant')
    bit_count, = read('I')
    need(1 < bit_count <= 50000, 'bit count')
    words = read(f'{(bit_count+31)//32}I')
    tail = read('3IB4I2B3II')
    need(at == len(raw) and tail == (0x42700000,0x3f800000,253,1,0,0,0x3e19999a,
                                    0x3f800000,0,0,0x3f800000,0x3f800000,0x3f800000,0),
         'unsupported clip tail')
    bits = sum(word << (32*i) for i,word in enumerate(words))
    def field(offset, width):
        need(0 <= offset and 0 < width <= 32 and offset+width <= bit_count, 'bit read extent')
        return (bits >> offset) & ((1<<width)-1)
    starts = sorted((-v, i) for i,v in enumerate(tracks) if v < 0)
    need(len(starts) == 19 and starts[0][0] == 1 and not field(0,1), 'track directory')
    need(all(0 <= v and v+2 < len(constants) for v in tracks if v >= 0), 'constant index')
    need(len({s for s,i in starts}) == len(starts), 'duplicate track offset')
    decoded = []
    for (offset,index),(end,_) in zip(starts,starts[1:]+[(bit_count,-1)]):
        component = index%3
        need(component in (0,2), 'unexpected compressed track component')
        keys = field(offset,20)
        dt,tangent,amplitude = (field(offset+20+5*i,5) for i in range(3))
        need(1 <= keys <= 25 and 1 <= dt <= 5 and tangent in (3,6) and amplitude in (10,14),
             'unsupported key layout')
        # Vector: 35 bit header + six 32-bit scale/bias words. Rotation:
        # 35 bit header, then an extra per-key bit (native 0x615084).
        header = 35 if component == 0 else 227
        stride = dt+tangent+3*amplitude+(component==0)
        need(offset+header+keys*stride == end, 'track extent differs from native reader')
        if component == 2:
            for i in range(6):
                word = field(offset+35+32*i,32)
                if i%2:
                    need(math.isfinite(struct.unpack('<f',struct.pack('<I',word))[0]), 'nonfinite bias')
        frames = [field(offset+header+j*stride,dt) for j in range(keys)]
        need(all(frames) and sum(frames)==prefix[0], 'key durations do not cover clip')
        decoded.append((index,keys,dt,tangent,amplitude,tuple(frames)))
    return dict(name=raw[:stop],prefix=prefix,tracks=tracks,bounds=bounds,
                constants=constants,bit_count=bit_count,words=words,tail=tail,decoded=tuple(decoded))


def serialize(clip, endian, name):
    pack=lambda fmt,*v: struct.pack(endian+fmt,*v)
    return (name+b'\0'+pack('8I',*clip['prefix'])+pack('90i',*clip['tracks'])+
            pack('6I',*clip['bounds'])+pack('I',len(clip['constants']))+
            pack('95I',*clip['constants'])+pack('I',clip['bit_count'])+
            pack(f"{len(clip['words'])}I",*clip['words'])+pack('3IB4I2B3II',*clip['tail']))


def convert(pc, xbox, pc_skeleton):
    need(sha(pc)==PC_SHA and sha(xbox)==XB_SHA and sha(pc_skeleton)==PC_SKELETON_SHA,
         'wrong original animation or PC skeleton')
    p,x = parse(pc,'<'),parse(xbox,'>')
    need(serialize(p,'<',p['name'])==pc and serialize(x,'>',x['name'])==xbox, 'source roundtrip')
    for key in ('prefix','bounds','constants','tail'):
        need(p[key]==x[key], 'PC/Xbox clip ABI differs: '+key)
    need(all((a<0 and b<0) or a==b for a,b in zip(p['tracks'],x['tracks'])), 'track assignment differs')
    result = serialize(x,'<',p['name'])
    decoded = parse(result,'<')
    need(serialize(decoded,'>',x['name'])==xbox, 'converted payload roundtrip')
    need(decoded['decoded']==x['decoded'], 'key decoding changed')
    report = {'resource_hash':f'{KEY:08x}','candidate_sha256':sha(result),
              'bytes':len(result),'pc_tracks':len(p['decoded']),'xbox_tracks':len(x['decoded']),
              'pc_keys':sum(t[1] for t in p['decoded']),'xbox_keys':sum(t[1] for t in x['decoded']),
              'pc_bits':p['bit_count'],'xbox_bits':x['bit_count'],'pc_skeleton_sha256':PC_SKELETON_SHA,
              'xbox_skeleton_verified':False,'live_game_verified':False,'installation_approved':False}
    return result,report


def source_records(pc_index, pc_animation_arc, pc_skeleton_arc, xbox_index, xbox_animation_arc):
    pc_index, xbox_index = pc_index.read_bytes(), xbox_index.read_bytes()
    need(sha(pc_index)==PC_INDEX_SHA and sha(xbox_index)==XB_INDEX_SHA,
         'wrong original index generation')
    p,x = evidence.groups(pc_index,'<'),evidence.groups(xbox_index,'>')
    def extract(path, group):
        need(4 <= path.stat().st_size <= 64<<20, 'source archive extent')
        raw=path.read_bytes()
        evidence.checked_arc(raw,group)
        return evidence.record(raw,group,KEY)
    return (extract(pc_animation_arc,p['Animations']),
            extract(xbox_animation_arc,x['Animations']),
            extract(pc_skeleton_arc,p['Skeletons']))


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('pc-index','pc-animation-arc','pc-skeleton-arc','xbox-index','xbox-animation-arc','out'):
        p.add_argument('--'+name,type=Path,required=True)
    a=p.parse_args()
    repo=Path(__file__).resolve().parents[2]
    out=a.out.resolve()
    need(out!=repo and repo not in out.parents,'private output outside source repository')
    result,report=convert(*source_records(a.pc_index,a.pc_animation_arc,a.pc_skeleton_arc,
                                          a.xbox_index,a.xbox_animation_arc))
    out.mkdir(parents=True,exist_ok=False)
    (out/'sky_animation.pc_candidate').write_bytes(result)
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(report,indent=2))


if __name__=='__main__':
    main()
