import unittest
from pc_breakable_collision_header_routes import CollisionHeaderRoutes, SOURCE_COLLISION_BODY


class CollisionHeaderTests(unittest.TestCase):
    def setUp(self):
        self.source = dict(class_id=0x5dba1685, body=SOURCE_COLLISION_BODY,
                           ids=(), tail=b'', name=b'Collision', w=(0, 0, 7, 1, 0, 1, 5, 0))
        self.native = dict(self.source, class_id=0xeeda7df3, tail=b'\0'*4+b'native')

    def observe(self, table, model, **changes):
        args = dict(source=self.source, native=self.native, source_role=(), native_role=())
        args.update(changes)
        table.observe(model, **args)

    def test_exact_header_pairs(self):
        table = CollisionHeaderRoutes()
        self.observe(table, 1)
        self.observe(table, 1)
        self.assertFalse(table.select(self.source, ())[0])
        self.observe(table, 2)
        target = dict(self.source, w=(0, 0, 7, 99, 0, 1, 5, 0), name=b'other')
        self.assertEqual(table.select(target, ()), ({(0xeeda7df3, (), None, b'native')}, {1, 2}))
        self.assertFalse(table.select(dict(target, w=(0, 0, 8, 99, 0, 1, 5, 0)), ())[0])
        self.assertFalse(table.select(target, ((b'decl', 32, False),))[0])

    def test_modified_header_not_witness(self):
        table = CollisionHeaderRoutes()
        self.observe(table, 1)
        self.observe(table, 2, native=dict(self.native, w=(0, 0, 7, 2, 0, 1, 5, 0)))
        self.observe(table, 3, native=dict(self.native, name=b'other'))
        self.assertFalse(table.select(self.source, ())[0])

    def test_incompatible_pair_veto(self):
        for dst in (dict(self.native, class_id=3), dict(self.native, ids=(9,)),
                    dict(self.native, tail=b'\x01\0\0\0native'),
                    dict(self.native, tail=b'\0'*4+b'other')):
            table = CollisionHeaderRoutes()
            self.observe(table, 1)
            self.observe(table, 2)
            self.assertTrue(table.select(self.source, ())[0])
            self.observe(table, 3, native=dst)
            self.assertFalse(table.select(self.source, ())[0])

    def test_no_rendered_or_unknown_body(self):
        table = CollisionHeaderRoutes()
        self.observe(table, 1, source_role=((b'decl', 32, False),))
        self.observe(table, 2, native_role=((b'decl', 32, False),))
        self.observe(table, 3, source=dict(self.source, body=b'unknown'))
        self.assertFalse(table.select(self.source, ())[0])
        self.observe(table, 4)
        self.observe(table, 5)
        self.assertFalse(table.select(dict(self.source, body=b'unknown'), ())[0])
        self.assertFalse(table.select(dict(self.source, ids=(10,)), ())[0])


if __name__ == '__main__':
    unittest.main()
