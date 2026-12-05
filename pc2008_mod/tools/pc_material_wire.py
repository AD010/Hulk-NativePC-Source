"""Retail PC ELastGen material wire, witnessed by HULK.EXE 0x5D77FB.

No Xbox-to-PC semantic equivalence is inferred. Preserve raw float bits and
all five byte fields. The standalone texture reference follows the counted
array (5DE286, 5D783B); it is not an opaque scalar or padding.
"""
from dataclasses import dataclass
import math
import struct
import zlib

TAIL = struct.Struct('<I8I3B3I2B')


def need(ok, reason):
    if not ok:
        raise ValueError(reason)


def f32(bits):
    return struct.unpack('<f', struct.pack('<I', bits))[0]


def bits32(value):
    return struct.unpack('<I', struct.pack('<f', value))[0]


@dataclass(frozen=True)
class PcMaterial:
    class_id: int
    textures: tuple
    extra_texture: int
    uv_scale: tuple
    uv_offset: tuple
    scroll: tuple
    rotation: int
    field_68: int
    field_6c: int
    field_6d: int
    blend_fix_byte: int
    color: tuple
    uv_enable: int
    uv_default_enable: int

    def texture_slots(self):
        """Original load order, including the final (possibly null) ID."""
        return (*self.textures, self.extra_texture)

    def references(self):
        return tuple(i for i in self.texture_slots() if i)

    def encode(self):
        need(0 < self.class_id <= 0xffffffff and len(self.textures) <= 2,
             'PC material class/count')
        need(all(len(v) == 2 for v in (self.uv_scale, self.uv_offset, self.scroll)) and
             len(self.color) == 3, 'PC material field width')
        floats = (*self.uv_scale, *self.uv_offset, *self.scroll,
                  self.rotation, self.field_68, *self.color)
        need(all(math.isfinite(f32(v)) for v in floats), 'nonfinite PC material')
        need(self.uv_enable in (0, 1) and self.uv_default_enable in (0, 1),
             'PC material UV flags')
        return (struct.pack('<II', self.class_id, len(self.textures)) +
                struct.pack('<%dI' % len(self.textures), *self.textures) +
                TAIL.pack(self.extra_texture, *floats[:8], self.field_6c,
                          self.field_6d, self.blend_fix_byte, *self.color,
                          self.uv_enable, self.uv_default_enable))

    def initial_numeric_writes(self):
        """Only witnessed writes by the PC deserializer, not live Draw values.

        Each tuple holds exactly the assigned component bits. A missing name
        means the loader did not write that parameter in this branch. The
        setter is conditional on the named slot existing in the PC effect.
        """
        out = {'AlphaMultiplier': (bits32(1.0),), 'ColorMultiplier': self.color,
               'BlendFix': (bits32(self.blend_fix_byte / 255.0),)}
        if self.uv_enable:
            out.update(UVScale=self.uv_scale, UVOffset=self.uv_offset,
                       uScrollPeriod=(self.scroll[0],), vScrollPeriod=(self.scroll[1],),
                       UVRotation=(self.rotation,))
        elif self.uv_default_enable:
            out.update(UVScale=(bits32(1.0), bits32(1.0)), UVRotation=(0,))
        return out


def decode(wire, key, texture_exists):
    """Decode class ID + native payload; validate the actual CRC and owners."""
    need(len(wire) >= 61 and zlib.crc32(wire) == key, 'PC material extent/CRC')
    cls, count = struct.unpack_from('<II', wire)
    need(cls and count <= 2 and len(wire) == 61 + count * 4, 'PC material shape')
    ids = struct.unpack_from('<%dI' % count, wire, 8)
    v = TAIL.unpack_from(wire, 8 + count * 4)
    result = PcMaterial(cls, ids, v[0], v[1:3], v[3:5], v[5:7], v[7], v[8],
                        v[9], v[10], v[11], v[12:15], v[15], v[16])
    need(all(texture_exists(i) for i in result.references()), 'PC material texture owner')
    need(result.encode() == wire, 'PC material roundtrip')
    return result
