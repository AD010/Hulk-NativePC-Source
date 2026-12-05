import unittest
from pc_breakable_duplicate_texture_routes import DuplicateTextureRoutes, possible_routes


class DuplicateTextureTests(unittest.TestCase):
    def setUp(self):
        self.src = dict(name=b'blinn2', w=(0, 0, 7, 1, 0, 1, 5, 0),
                        class_id=1, body=b'12345678data', ids=(10, 10), tail=b'abc')
        self.dst = dict(self.src, class_id=0xa9d2b907, ids=(10,), tail=b'\0'*4+b'native')
        self.role = ((b'declaration', 28, False),)

    def observe(self, table, model, src=None, dst=None, native_role=None):
        table.observe(model, self.src if src is None else src,
                      self.dst if dst is None else dst, self.role,
                      self.role if native_role is None else native_role)

    def test_identical_output_multiple_slot_assignments(self):
        table = DuplicateTextureRoutes()
        self.assertEqual(len(possible_routes(self.src, self.dst)), 2)
        self.observe(table, 1)
        self.observe(table, 1)
        self.assertFalse(table.select(self.src, self.role)[0])
        self.observe(table, 2)
        routes, owners = table.select(self.src, self.role)
        self.assertEqual(routes, {(0xa9d2b907, (0,), None, b'native')})
        self.assertEqual(owners, {1, 2})
        self.assertFalse(table.select(dict(self.src, ids=(10, 11)), self.role)[0])
        self.assertFalse(table.select(self.src, ())[0])

    def test_conflicting_and_unrepresentable_pairs_veto(self):
        for change in (dict(self.dst, class_id=2), dict(self.dst, ids=(99,)),
                       dict(self.dst, tail=b'\0'*4+b'other')):
            table = DuplicateTextureRoutes()
            self.observe(table, 1)
            self.observe(table, 2)
            self.assertTrue(table.select(self.src, self.role)[0])
            self.observe(table, 2, dst=change)
            self.assertFalse(table.select(self.src, self.role)[0])

    def test_extra_texture_and_cross_witness_intersection(self):
        table = DuplicateTextureRoutes()
        native = dict(self.dst, tail=(10).to_bytes(4, 'little')+b'native')
        self.observe(table, 1, dst=native)
        distinct = dict(self.src, ids=(10, 11))
        self.observe(table, 2, src=distinct, dst=native)
        self.assertEqual(table.select(self.src, self.role)[0], {(0xa9d2b907, (0,), 0, b'native')})
        self.observe(table, 3, src=dict(self.src, ids=(11, 10)), dst=native)
        self.assertFalse(table.select(self.src, self.role)[0])

    def test_role_name_header_and_bound(self):
        table = DuplicateTextureRoutes()
        self.observe(table, 1, native_role=())
        self.observe(table, 2, dst=dict(self.dst, name=b'other'))
        self.observe(table, 3, dst=dict(self.dst, w=(0,0,8,1,0,1,5,0)))
        self.assertFalse(table.select(self.src, self.role)[0])
        self.assertFalse(possible_routes(dict(self.src, ids=(10,)*65), dict(self.dst, ids=(10,10))))
        table = DuplicateTextureRoutes()
        for model in (1, 2):
            self.observe(table, model, dst=dict(self.dst, class_id=0xeeda7df3))
        self.assertFalse(table.select(self.src, self.role)[0])


if __name__ == '__main__':
    unittest.main()
