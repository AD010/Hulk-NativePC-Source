#!/usr/bin/env python3
"""Validate USA XDK 6534 shader metadata against private mapped PPC and SHADEREF.ARC."""
import argparse
import hashlib
import struct
from pathlib import Path

PE_SHA = 'aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29'
ARC_SHA = 'c335e0ad39be455e34dcf6e02dfbcac74d17184c6a39ceb38411cf9be42e89dd'
BASE = 0x82000000
EVIDENCE = (
    (0x82873e78, 0x82873ecc, 'be35f6e3393f3e5ef4b7f94e8ceb144f992d12c2ba17dd2f9775e5987cb0dc62'),
    (0x828a0d38, 0x828a0e5c, '588b2e8804a7bf5e47d8cf8f0068fbe710d9dab84492326c22bfaa117223acaf'),
    (0x828a0e60, 0x828a0f5c, '8e81eb49dcdac0bc1807519d25562c0f99a281e2cd89743b64c65c9ec31f2786'),
    (0x828a2b34, 0x828a2b5c, '273f3e9b7c6a8008a5afbe546ae49fb52d45daf3ec15e940eda771da1483a834'),
    (0x828a2e90, 0x828a2eb0, '36449e9c62c1c4172c4b331ef67b50773ef2de503fb643ff58c121f8eb8b4970'),
    (0x828742fc, 0x82874330, 'afc389cc54d8c35a1c1a3a06b30a409e7315c69bd73cafa9997a84ffeb49f233'),
)

def require(condition, message):
    if not condition:
        raise ValueError(message)

def digest(data):
    return hashlib.sha256(data).hexdigest()

def audit(image, arc):
    require(digest(image) == PE_SHA, 'Wrong USA mapped image')
    require(digest(arc) == ARC_SHA, 'Wrong USA shader archive')
    for start, end, sha in EVIDENCE:
        require(digest(image[start-BASE:end-BASE]) == sha, 'PPC evidence mismatch')
    counts = [0, 0]
    different = 0
    max_elements = 0
    for stage in (0, 1):
        magic = bytes((0x10, 0x2a, 0x11, stage))
        cursor = -1
        while (cursor := arc.find(magic, cursor + 1)) >= 0:
            if cursor + 36 > len(arc):
                continue
            virtual, physical, _, constant, _, desc = struct.unpack_from('>6I', arc, cursor + 4)
            if not (36 <= desc < virtual - 24 and 36 <= constant < virtual and
                    0 < physical < 1000000 and cursor + virtual + physical <= len(arc)):
                continue
            code, size = struct.unpack_from('>2I', arc, cursor + desc)
            if not size or size % 12 or code + size > physical:
                continue
            require(desc + (36 if stage else 32) <= virtual, 'Truncated stage metadata')
            info = struct.unpack_from('>6I', arc, cursor + desc)
            interpolators = (info[5] >> 5) & 31
            if stage:
                skip, elements, auxiliary = struct.unpack_from('>3I', arc, cursor + desc + 24)
                start = 36 + 4 * skip
                count = elements + interpolators
                different += auxiliary != interpolators
                max_elements = max(max_elements, elements)
                require(elements <= 64, 'Too many vertex elements')
            else:
                start, count = 32, interpolators
            require(interpolators <= 16 and desc + start + 4 * count <= virtual,
                    'Stage metadata exceeds virtual image')
            counts[stage] += 1
    require(counts == [2597, 2597], f'Unexpected container coverage: {counts}')
    return counts, different, max_elements

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('mapped_pe', type=Path)
    p.add_argument('shaderef_arc', type=Path)
    a = p.parse_args()
    counts, different, max_elements = audit(a.mapped_pe.read_bytes(), a.shaderef_arc.read_bytes())
    print(f'PS={counts[0]}, VS={counts[1]}, VS count-field differences={different}, max VS elements={max_elements}')
