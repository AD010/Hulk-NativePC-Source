import struct
import unittest
import zlib
from dataclasses import replace
from pc_material_wire import PcMaterial, bits32, decode


class MaterialWireTest(unittest.TestCase):
    def setUp(self):
        one, zero = bits32(1.0), 0
        self.m = PcMaterial(1, (2, 3), 4, (one, one), (zero, zero),
                            (zero, zero), zero, zero, 1, 1, 128,
                            (one, one, one), 1, 0)

    def read(self, wire, exists=lambda x: x in (2, 3, 4), key=None):
        return decode(wire, zlib.crc32(wire) if key is None else key, exists)

    def test_roundtrip(self):
        wire = self.m.encode()
        self.assertEqual(len(wire), 69)
        self.assertEqual(self.read(wire), self.m)
        self.assertEqual(self.read(wire).references(), (2, 3, 4))
        self.assertEqual(struct.unpack_from('<I', wire, 16)[0], 4)

    def test_rejects_missing_extra(self):
        with self.assertRaises(ValueError):
            self.read(self.m.encode(), lambda x: x != 4)

    def test_corruption(self):
        wire = self.m.encode()
        for bad in (wire[:-1], wire + b'\0', wire[:4] + struct.pack('<I', 3) + wire[8:]):
            with self.assertRaises(ValueError):
                self.read(bad)
        with self.assertRaises(ValueError):
            self.read(wire, key=zlib.crc32(wire) ^ 1)
        bad = bytearray(wire)
        struct.pack_into('<I', bad, 20, 0x7fc00000)
        with self.assertRaises(ValueError):
            self.read(bytes(bad))

    def test_initial_writes(self):
        writes = self.m.initial_numeric_writes()
        self.assertEqual(writes['BlendFix'], (bits32(128/255),))
        self.assertEqual(writes['ColorMultiplier'], self.m.color)
        self.assertEqual(writes['UVScale'], self.m.uv_scale)
        off = replace(self.m, uv_enable=0)
        self.assertNotIn('UVScale', off.initial_numeric_writes())
        self.assertNotIn('UVOffset', off.initial_numeric_writes())
        default = replace(off, uv_default_enable=1).initial_numeric_writes()
        self.assertEqual(default['UVScale'], (bits32(1), bits32(1)))
        self.assertEqual(default['UVRotation'], (0,))
        self.assertNotIn('UVOffset', default)
        self.assertNotIn('uScrollPeriod', default)

    def test_null_extra(self):
        m = replace(self.m, extra_texture=0)
        self.assertEqual(self.read(m.encode()).references(), (2, 3))
        self.assertEqual(self.read(m.encode()).texture_slots(), (2, 3, 0))


if __name__ == '__main__':
    unittest.main()
