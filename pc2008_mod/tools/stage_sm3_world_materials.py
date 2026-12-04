#!/usr/bin/env python3
"""Stage original Metal/Plastic material wires, without replacing game files.

Reuses the sequential model parser. The per-model surface ordinal is retained:
a material key alone is not a live mesh identity. All original scalar bits,
class and texture IDs survive; no dynamic material values are synthesized.
"""
import argparse
import hashlib
from pathlib import Path
import struct
import tempfile
import zlib
from collections import Counter
from audit_model_material_layout import PINS, need, sha, surfaces, evidence

WIRE_SHA = '0a6e9d2c4f125402abd47450a83ae843c5d0735554e7d4dc6cdc76c93454ea56'
CLASSES = {0x4d82b383: (5,7,52), 0x2d7fc44c: (1,6,40)}

def build(index, archive):
    need(sha(index)==PINS['xb_index'] and sha(archive)==PINS['xb_models'],
         'original USA source identity')
    groups=evidence.groups(index,'>');rows=groups['Models']
    evidence.checked_arc(archive,rows)
    records=[];counts=Counter();unique={}
    for key in sorted(rows):
        raw=evidence.record(archive,rows,key)
        _,_,ms=surfaces(raw,key,'>',groups['Textures'])
        for m in ms:
            cls=m['class_crc32']
            if cls not in CLASSES:continue
            a,b,n=CLASSES[cls]
            wire=raw[m['header_offset']+40:m['end']]
            material=m['material_key']
            need(len(wire)==n and struct.unpack_from('>4I',wire)==(cls,a,b,4)
                 and zlib.crc32(wire)==material,'material wire')
            need(struct.unpack_from('>4I',wire,16)==tuple(m['texture_ids']),
                 'original texture identity')
            need(material not in unique or unique[material]==wire,'material key collision')
            unique[material]=wire
            records.append(struct.pack('<4I',key,m['ordinal'],material,n)+wire)
            counts[cls]+=1
    need(counts=={0x4d82b383:2817,0x2d7fc44c:845} and len(unique)==978,
         'world material census')
    result=b'HSM3WIR1'+struct.pack('<II',1,len(records))+b''.join(records)
    need(sha(result)==WIRE_SHA,'original material bank identity')
    return result

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for n in ('index','archive','out'):p.add_argument('--'+n,type=Path,required=True)
    a=p.parse_args()
    out=a.out.resolve();root=Path(__file__).resolve().parents[2]
    need(not out.exists() and out!=root and root not in out.parents
         and all(out!=v.resolve() for v in (a.index,a.archive)),'fresh private output required')
    result=build(a.index.read_bytes(),a.archive.read_bytes())
    out.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out.parent) as tmp:
        stage=Path(tmp)/'wire.bin';stage.write_bytes(result);stage.rename(out)
    print('3662 original source materials; no game activation or rendering claim')

if __name__=='__main__':main()
