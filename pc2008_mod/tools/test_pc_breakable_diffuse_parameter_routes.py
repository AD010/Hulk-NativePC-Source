import unittest
import struct
from pc_breakable_diffuse_parameter_routes import (
    RIGID, select_diffuse_route, authenticate_pc, source_diffuse_ordinals,
)


class DiffuseParameterRoutes(unittest.TestCase):
    def setUp(self):
        self.source = {'class_id': 7, 'ids': (13, 17, 19)}
        self.native = {'class_id': RIGID, 'ids': (23,), 'tail': bytes(53)}
        self.schemas = {7: (1,)}

    def select(self):
        return select_diffuse_route(self.source, self.native, self.schemas)

    def test_distinct_native_diffuse_uses_source_slot(self):
        self.assertEqual(self.select(), (RIGID, (1,), None, bytes(49)))

    def test_existing_exact_diffuse(self):
        self.native['ids'] = (17,)
        self.assertEqual(self.select()[1], (1,))

    def test_conflicting_source_parameter(self):
        self.native['ids'] = (19,)
        self.assertIsNone(self.select())

    def test_second_texture(self):
        self.native['ids'] = (23, 17)
        self.assertIsNone(self.select())

    def test_extra_texture(self):
        self.native['tail'] = struct.pack('<I', 31) + bytes(49)
        self.assertIsNone(self.select())

    def test_wrong_class(self):
        self.native['class_id'] = 11
        self.assertIsNone(self.select())

    def test_missing_or_ambiguous_schema(self):
        for x in ((), (0, 1), (3,)):
            self.schemas[7] = x
            self.assertIsNone(self.select())

    def test_invalid_original_identity(self):
        with self.assertRaises(ValueError):
            authenticate_pc(b'fake', b'LowOpaque\0')
        with self.assertRaises(ValueError):
            source_diffuse_ordinals(b'HSM3WIR2')


if __name__ == '__main__':
    unittest.main()
