"""Read-only Xbox DATASETS slot census. Never emits an installable ARC.

A nominal IND range can end inside the final record or Deflate chunk.
The next indexed allocation is a hard boundary. Extra bytes are read only
when the envelope explicitly requires them; identity and payload length
are validated against the embedded record, not silently substituted.
"""
import struct
import zlib

LIMIT = 160 << 20
MAX_TAIL = 4095


def require(ok, message):
    if not ok:
        raise ValueError(message)


def decode_slot(raw, tail, index, key):
    """index: lower-case group -> hash -> (offset, size, reserved).

    tail must come from the same ARC, immediately after the nominal range,
    bounded by the next indexed allocation. Returns original record bytes,
    never a global replacement mapping. Mismatches remain explicit.
    """
    require(14 <= len(raw) <= LIMIT and len(tail) <= MAX_TAIL, 'slot extent')
    require(raw[4:9] == b'\x01\0\x01\0\0', 'Xbox platform header')
    nominal = len(raw)
    prefix, = struct.unpack_from('>I', raw)
    require(13 <= prefix <= nominal + 4, 'Xbox prefix')
    if prefix > nominal:
        require(prefix == nominal + 4 and len(tail) >= 4, 'uncompressed slot tail')
        raw = raw + tail[:4]
    padding = 0
    if prefix < len(raw):
        out = bytearray(raw[:prefix])
        pos = prefix
        while pos < len(raw):
            remaining = len(raw) - pos
            if remaining < 4 or raw[pos:pos+4] == b'\0'*4:
                require(not any(raw[pos:]), 'nonzero chunk tail')
                padding = remaining
                break
            size, = struct.unpack_from('>I', raw, pos)
            pos += 4
            require(size >= 30, 'chunk extent')
            end = pos + size
            if end > len(raw):
                require(len(raw) == nominal and end <= nominal + len(tail), 'chunk crosses physical slot')
                raw = raw + tail[:end-nominal]
            h = struct.unpack_from('<I5H3I2H', raw, pos)
            require(h[:7] == (0x04034b50,0,0,8,0,0,0) and h[7] == size-30
                    and 0 < h[8] <= 65536 and h[9:] == (0,0), 'chunk header')
            d = zlib.decompressobj(-15)
            payload = d.decompress(raw[pos+30:end], 65537)
            require(len(payload) == h[8] and d.eof and not d.unused_data
                    and not d.unconsumed_tail and len(out)+len(payload) <= LIMIT, 'chunk decoded extent')
            out.extend(payload)
            pos = end
        decoded = out
    else:
        decoded = raw
    at = 9

    def word():
        nonlocal at
        require(at+4 <= len(decoded), 'field extent')
        v, = struct.unpack_from('>I', decoded, at)
        at += 4
        return v

    def string():
        nonlocal at
        z = decoded.find(b'\0', at, min(at+512, len(decoded)))
        require(z > at and all(32 <= b < 127 for b in decoded[at:z]), 'dataset name')
        s = bytes(decoded[at:z])
        at = z+1
        return s

    count = word()
    name = string()
    require(count <= 26 and zlib.crc32(name.upper()) == key, 'dataset identity')
    groups = {}
    differences = []
    for _ in range(count):
        group = string().decode('ascii').lower()
        require(group in index and group not in groups, 'group identity')
        count = word()
        require(count <= len(index[group]), 'resource count')
        records = {}
        for _ in range(count):
            rid, size, reserved = word(), word(), word()
            require(rid not in records and rid in index[group] and size > 0 and reserved == 0
                    and at+size <= len(decoded), 'embedded identity/extent')
            indexed_size = index[group][rid][1]
            if indexed_size != size:
                differences.append((group, rid, indexed_size, size))
            records[rid] = bytes(decoded[at:at+size])
            at += size
        groups[group] = records
    require(at == len(decoded), 'dataset trailing bytes')
    return name, groups, {'extended_bytes': len(raw)-nominal, 'padding_bytes': padding,
                          'size_differences': differences}
