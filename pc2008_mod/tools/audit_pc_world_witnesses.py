#!/usr/bin/env python3
"""Read-only evidence for two original EoR object property references.

No resource conversion, executable patching, or proprietary payload output.
The two first-property layouts are deliberately limited to authenticated
original tree_d_big and skydomedynamic records, not a generic object VM.
"""
import argparse
import collections
import hashlib
import json
import re
import struct
import zlib
from pathlib import Path

PINS = {
    'pc_index': '3309ac7650c53c7bf64f797f962f6c5961c33774718347a2a0999fc04b04a33a',
    'xb_index': '46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820',
    'pc_objects': '2d080575a4608f6ebf0fb04f1005a3f8b2ec96233fb4cb6e5e790af7d0d4f7b5',
    'xb_objects': '35c9a1d502f62a0fd4e3ef73da204195ead4598f132f21763f66d168d7801815',
    'pc_quickdatas': '03a6f92ae18dbe27e84f5eccac4304489c42754fd5f44271e1306372a73c65aa',
    'xb_quickdatas': '1a18692e8161783758382e61ef693821837ac0ce9dbe6ee5f82546cddd7343db',
}


def need(ok, reason):
    if not ok:
        raise ValueError(reason)


def crc(name):
    return zlib.crc32(name.upper())


def groups(data, endian):
    n, = struct.unpack_from(endian+'I', data)
    need(n == 52, 'index group count')
    offsets = struct.unpack_from(endian+'53I', data, 4)
    need(offsets[0] >= 216 and offsets[-1] <= len(data) and
         all(a <= b for a,b in zip(offsets, offsets[1:])), 'index offsets')
    result = {}
    for a,b,c in zip(offsets[::2], offsets[1::2], offsets[2::2]):
        name = data[a:b].split(b'\0',1)[0].decode('ascii')
        count, = struct.unpack_from(endian+'I', data, b)
        need(name not in result and c-b == 4+16*count, 'index group layout')
        ids = struct.unpack_from(endian+f'{count}I', data, b+4)
        need(len(set(ids)) == count, 'duplicate resource ID')
        result[name] = {key:struct.unpack_from(endian+'III', data, b+4+4*count+12*i)
                        for i,key in enumerate(ids)}
    return result


def checked_arc(data, rows):
    last = max(off+size for off,size,_ in rows.values())
    need(int.from_bytes(data[:4], 'little') == last <= len(data), 'ARC/index generation mismatch')
    prev = 4
    for off,size,reserved in sorted(rows.values()):
        need(not reserved and size > 0 and off >= prev and off+size <= last, 'ARC extent')
        prev = off+size


def record(data, rows, key):
    off,size,_ = rows[key]
    return data[off:off+size]


def header(raw, key):
    m = re.match(rb'([ -~]+)\x00(.{4})([A-Za-z_][A-Za-z0-9_:]*)\x00', raw, re.S)
    if not m or crc(m[1]) != key:
        return None
    return m[1],m[3],m.end()


def first_ref(raw, key, endian, cls, prop):
    h = header(raw,key)
    need(h and h[1] == cls, 'object class mismatch')
    at = h[2]
    need(raw[at:at+5] == b'\xbb\0\0\0\0' and raw[at+5] == 0xbb, 'property envelope')
    count,length = struct.unpack_from(endian+'II',raw,at+6)
    start = at+14; end = start+length
    need(0 < count <= 1024 and end+15 <= len(raw), 'property name extent')
    names = raw[start:end].split(b'\0')
    need(names[-1] == b'' and len(names)==count+1 and names[0]==prop, 'property name table')
    need(raw[end] == 0xbb and struct.unpack_from(endian+'II',raw,end+1)==(crc(prop),0)
         and raw[end+9] == 0x64, 'first reference token')
    target, = struct.unpack_from(endian+'I',raw,end+10)
    stop = raw.index(b'\0',end+14)
    path = raw[end+14:stop]
    need((target == 0 and not path) or (target != 0 and crc(path.rsplit(b'\\',1)[-1].rsplit(b'.',1)[0])==target),
         'reference name/ID mismatch')
    return target


def quickdata(raw, key, endian):
    need(len(raw)>=72 and struct.unpack_from(endian+'II',raw)==(72,72), 'QuickData header')
    name = raw[40:72].split(b'\0',1)[0]
    need(crc(name)==key, 'QuickData identity')
    return len(raw)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in PINS:
        parser.add_argument('--'+name.replace('_','-'),type=Path,required=True)
    a=parser.parse_args(); data={}
    for name,pin in PINS.items():
        data[name]=getattr(a,name).read_bytes()
        need(hashlib.sha256(data[name]).hexdigest()==pin,'wrong original '+name)
    P=groups(data['pc_index'],'<'); X=groups(data['xb_index'],'>')
    objects={}; report={}
    for label,idx,e in [('pc',P,'<'),('xb',X,'>')]:
        ob=data[label+'_objects']; qd=data[label+'_quickdatas']
        checked_arc(ob,idx['Objects']); checked_arc(qd,idx['QuickDatas'])
        objects[label]={k:h for k in idx['Objects'] if (h:=header(record(ob,idx['Objects'],k),k))}
        counts=collections.Counter(h[1].decode() for h in objects[label].values())
        tree=first_ref(record(ob,idx['Objects'],0x0147936d),0x0147936d,e,b'EIBruceBreakable',b'BreakableData')
        star=first_ref(record(ob,idx['Objects'],0xdf45ec5d),0xdf45ec5d,e,b'EISkyDomeDynamic',b'StarModel')
        need(tree in idx['QuickDatas'] and (not star or star in idx['Models']),'missing indexed target')
        report[label]={'parsed_object_headers':len(objects[label]),'classes':dict(sorted(counts.items())),
            'tree_quickdata':f'{tree:08x}','tree_quickdata_bytes':quickdata(record(qd,idx['QuickDatas'],tree),tree,e),
            'star_model':f'{star:08x}'}
    shared=objects['pc'].keys()&objects['xb'].keys()
    report['paired_headers']=len(shared)
    report['changed_class']=sum(objects['pc'][k][1]!=objects['xb'][k][1] for k in shared)
    need(report['pc']['tree_quickdata']=='64da397e' and report['xb']['tree_quickdata']=='8b185240' and
         report['pc']['star_model']=='00000000' and report['xb']['star_model']=='1978ab74', 'witness drift')
    print(json.dumps(report,indent=2,sort_keys=True))


if __name__=='__main__':
    main()
