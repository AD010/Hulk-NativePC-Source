"""Legacy PC mesh wire projection for one authenticated explicit-skin layout.

Not a material conversion: tangent and Xbox ordinal are absent in the PC
layout. Keep the original source record for authored shader execution.
"""
import math
import struct

SOURCE_DECL = bytes.fromhex('0200000c10060010100300142e05001c100100201102002400050100')
PC_DECL = bytes.fromhex('0200000c040300100305002004010024050200')


def need(ok, reason):
    if not ok:
        raise ValueError(reason)


def project_mesh(raw, material):
    """Translate one complete source mesh (starts at material ordinal).

    Caller must independently establish the destination material ordinal,
    original resource identity and shader compatibility before admission.
    """
    need(isinstance(material, int) and 0 <= material < 1024, 'material ordinal')
    at = 7 + len(SOURCE_DECL)
    need(len(raw) >= at + 7 and raw[4:7] == bytes((7, 40, 0)) and
         raw[7:at] == SOURCE_DECL, 'source layout')
    need(int.from_bytes(raw[:4], 'big') < 1024, 'source material ordinal')
    ni = int.from_bytes(raw[at:at+3], 'big')
    nv, = struct.unpack_from('>I', raw, at+3)
    ib = at+7
    vb = ib+2*ni
    end = vb+40*nv
    need(3 <= ni <= 65535 and ni % 3 == 0 and 3 <= nv <= 65535 and
         end+6 <= len(raw), 'mesh extent')
    indices = struct.unpack_from(f'>{ni}H', raw, ib)
    need(max(indices) == nv-1, 'index bounds')
    count, = struct.unpack_from('>H', raw, end)
    need(1 <= count <= 31 and len(raw) == end+6+2*count and
         raw[-4:] == bytes(4), 'palette extent')
    palette = struct.unpack_from(f'>{count}H', raw, end+2)
    need(len(set(palette)) == count and max(palette) <= 121, 'palette identity')
    out = bytearray(struct.pack('<IBBB', material, 5, 40, 0) + PC_DECL)
    out += struct.pack(f'<II{ni}H', ni, nv, *indices)
    for i in range(nv):
        v = raw[vb+i*40:vb+(i+1)*40]
        pos = struct.unpack_from('>3f', v)
        need(all(math.isfinite(x) and abs(x) <= 1e6 for x in pos), 'position')
        uv_bits = struct.unpack_from('>4H', v, 20)
        need(all((x & 0x7c00) != 0x7c00 for x in uv_bits), 'extended half')
        uv = struct.unpack_from('>4e', v, 20)
        need(sum(v[28:32]) == 255 and max(v[32:36]) < count, 'skin lanes')
        need(struct.unpack_from('>f', v, 36)[0] == i % 16384, 'ordinal')
        # Preserve source weight/index pairing; PC serializes both in reverse
        # byte order. Do not borrow indices from a same-topology PC mesh.
        out += struct.pack('<3f', *pos) + v[16:20][::-1]
        out += struct.pack('<4f', *uv) + v[28:32][::-1] + v[32:36][::-1]
    out += struct.pack(f'<H{count}H', count, *palette) + bytes(4)
    return bytes(out)
