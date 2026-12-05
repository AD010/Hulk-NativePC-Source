import struct
import unittest
from pc_material_texture_route import make_texture_route


class TextureRouteTest(unittest.TestCase):
    def tail(self, extra):
        return struct.pack('<I', extra) + bytes(range(49))

    def test_rebind_extra_and_counted(self):
        r = make_texture_route((10, 20, 30), (30, 10), self.tail(20))
        counted, tail = r.apply((100, 200, 300), lambda t: t in (100, 200, 300))
        self.assertEqual(counted, (300, 100))
        self.assertEqual(tail, self.tail(200))
        self.assertEqual(r.apply((10, 20, 30), lambda t: True), ((30, 10), self.tail(20)))

    def test_null_extra(self):
        r = make_texture_route((10,), (), self.tail(0))
        self.assertEqual(r.apply((20,), lambda t: False), ((), self.tail(0)))

    def test_missing_ambiguous_extra(self):
        for source in ((10, 30), (10, 20, 20)):
            with self.assertRaises(ValueError):
                make_texture_route(source, (10,), self.tail(20))

    def test_missing_native_target(self):
        r = make_texture_route((10, 20), (10,), self.tail(20))
        with self.assertRaises(ValueError):
            r.apply((100, 200), lambda t: t == 100)
        with self.assertRaises(ValueError):
            r.apply((100,), lambda t: True)
        with self.assertRaises(ValueError):
            r.apply((100, 0), lambda t: True)

    def test_invalid_wire(self):
        for tail in (b'', self.tail(20) + b'\0'):
            with self.assertRaises(ValueError):
                make_texture_route((10, 20), (10,), tail)
        with self.assertRaises(ValueError):
            make_texture_route((10, 10), (10,), self.tail(0))


if __name__ == '__main__':
    unittest.main()
