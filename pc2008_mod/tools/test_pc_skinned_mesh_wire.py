import struct
import unittest
from pc_skinned_mesh_wire import PC_DECL, SOURCE_DECL, project_mesh


def fixture():
    b = bytearray(struct.pack('>IBBB', 2, 7, 40, 0) + SOURCE_DECL)
    b += bytes((0, 0, 3)) + struct.pack('>I3H', 3, 0, 1, 2)
    for i in range(3):
        b += struct.pack('>3f', i, -0.0, 2.0) + bytes((1, 2, 3, 4, 5, 6, 7, 8))
        b += struct.pack('>4e', .5, -.25, 0, 1) + bytes((128, 127, 0, 0, 1, 0, 1, 0))
        b += struct.pack('>f', i)
    b += struct.pack('>3H', 2, 11, 7) + bytes(4)
    return b


class TestWire(unittest.TestCase):
    def test_exact(self):
        expected = bytearray(struct.pack('<IBBB', 9, 5, 40, 0) + PC_DECL)
        expected += struct.pack('<II3H', 3, 3, 0, 1, 2)
        for i in range(3):
            expected += struct.pack('<3f', i, -0.0, 2.0) + bytes((8, 7, 6, 5))
            expected += struct.pack('<4f', .5, -.25, 0, 1) + bytes((0, 0, 127, 128, 0, 1, 0, 1))
        expected += struct.pack('<3H', 2, 11, 7) + bytes(4)
        self.assertEqual(project_mesh(fixture(), 9), expected)

    def test_reject(self):
        b = fixture()
        for i in range(len(b)):
            with self.assertRaises(ValueError):
                project_mesh(b[:i], 9)
        vb = 7 + len(SOURCE_DECL) + 7 + 6
        for offset, value in ((4, 6), (vb+20, 0x7c), (vb+28, 127),
                              (vb+34, 2), (vb+36, 0x3f), (len(b)-1, 1)):
            bad = b.copy()
            bad[offset] = value
            with self.assertRaises(ValueError):
                project_mesh(bad, 9)
        with self.assertRaises(ValueError):
            project_mesh(b, 1024)


if __name__ == '__main__':
    unittest.main()
