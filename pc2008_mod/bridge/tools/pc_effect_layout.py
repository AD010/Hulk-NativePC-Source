#!/usr/bin/env python3
"""Sequential PC EoR ShaderEffect records; private SM3 serialization candidates.
Unknown header/technique/tail fields are retained, not interpreted as render state.
A successful roundtrip is not proof that new compiled programs satisfy the ABI.
"""
import hashlib
import re
import struct
import zlib

from d3d9_programs import VERSIONS, program_end, scan_programs


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def name_at(data, at):
    end = data.find(b'\0', at, at+129)
    require(end > at and re.fullmatch(rb'[A-Za-z_][A-Za-z0-9_]*', data[at:end]), 'invalid effect name field')
    return data[at:end].decode('ascii'), end+1


def inspect_effect(data):
    name, at = name_at(data, 0)
    require(at+14 <= len(data), 'truncated effect header')
    techniques, vertices, pixels = data[at:at+3]
    at += 14
    tech = []
    for _ in range(techniques):
        label, at = name_at(data, at)
        require(at+13 <= len(data) and struct.unpack_from('<I', data, at)[0] ==
                zlib.crc32(label.encode('ascii')), 'technique identity/extent mismatch')
        tech.append(label)
        at += 13
    programs = []
    for stage, count in (('VS', vertices), ('PS', pixels)):
        for ordinal in range(count):
            label, at = name_at(data, at)
            require(at+4 <= len(data), 'missing program length')
            size, = struct.unpack_from('<I', data, at)
            start, stop = at+4, at+4+size
            require(12 <= size <= 524288 and stop <= len(data), 'invalid program length')
            version, = struct.unpack_from('<I', data, start)
            require(VERSIONS.get(version) == stage and program_end(data, start) == stop,
                    'program stage or declared length mismatch')
            programs.append(dict(stage=stage, ordinal=ordinal, name=label, length_offset=at,
                                 start=start, end=stop, version=version,
                                 sha256=hashlib.sha256(data[start:stop]).hexdigest()))
            at = stop
    require([(r['start'],r['end'],r['version']) for r in programs] == list(scan_programs(data)),
            'sequential and independent shader scans disagree')
    return dict(name=name, techniques=tech, programs=programs, tail_offset=at)


def serialize_candidate(original, replacements=None):
    """Rebuild the original byte layout or an isolated all-program SM3 candidate.

    replacements is keyed by (stage, ordinal); no partial SM2/SM3 mix.
    This does not validate constant, declaration, technique or render-state ABI.
    Never install a changed result solely because this function accepts it.
    """
    layout = inspect_effect(original)
    rows = layout['programs']
    keys = {(r['stage'], r['ordinal']) for r in rows}
    require(replacements is None or (keys and set(replacements) == keys), 'complete effect replacement required')
    parts, cursor = [], 0
    for r in rows:
        code = original[r['start']:r['end']] if replacements is None else replacements[r['stage'],r['ordinal']]
        if replacements is not None:
            expected = 0xfffe0300 if r['stage'] == 'VS' else 0xffff0300
            require(len(code) >= 12 and struct.unpack_from('<I', code)[0] == expected and
                    program_end(code, 0) == len(code), 'invalid native SM3 candidate program')
        parts.extend((original[cursor:r['length_offset']], struct.pack('<I', len(code)), code))
        cursor = r['end']
    parts.append(original[cursor:])
    result = b''.join(parts)
    new = inspect_effect(result)
    require(new['name'] == layout['name'] and new['techniques'] == layout['techniques'] and
            [(r['stage'],r['ordinal'],r['name']) for r in new['programs']] ==
            [(r['stage'],r['ordinal'],r['name']) for r in rows] and
            result[new['tail_offset']:] == original[layout['tail_offset']:], 'effect layout drift')
    return result
