import unittest
from pc_breakable_active_material_routes import ActiveMaterialRoutes, mesh_roles


class ActiveMaterialTests(unittest.TestCase):
    def setUp(self):
        self.source = dict(name=b'Blinn1', w=(0, 0, 7, 1, 0, 1, 5, 0),
                           class_id=1, body=b'12345678data', ids=(10, 20), tail=b'abc')
        self.native = dict(self.source, name=b'blinn1', w=(0, 0, 7, 2, 0, 1, 5, 0))
        self.role = ((b'declaration', 32, False),)
        self.route = (0xbb1a407d, (0,), None, b'native')

    def observe(self, table, model, **changes):
        args = dict(source=self.source, native=self.native, source_role=self.role,
                    native_role=self.role, route=self.route)
        args.update(changes)
        table.observe(model, **args)

    def test_independent_active_witnesses(self):
        table = ActiveMaterialRoutes()
        self.observe(table, 1)
        self.observe(table, 1)
        self.assertFalse(table.select(self.source, self.role)[0])
        self.observe(table, 2)
        self.assertEqual(table.select(self.source, self.role), ({self.route}, {1, 2}))
        # Word 3 preserved in the serializer, not part of the family.
        target = dict(self.source, w=(0, 0, 7, 99, 0, 1, 5, 0))
        self.assertEqual(table.select(target, self.role)[0], {self.route})
        self.assertFalse(table.select(target, ())[0])
        self.assertFalse(table.select(target, ((b'declaration', 52, False),))[0])
        self.assertFalse(table.select(dict(target, tail=b'changed'), self.role)[0])

    def test_unreferenced_or_mismatched_witness(self):
        table = ActiveMaterialRoutes()
        self.observe(table, 1, native_role=())
        self.observe(table, 2, source_role=())
        self.observe(table, 3, native=dict(self.native, name=b'other'))
        self.observe(table, 4, native=dict(self.native, w=(0, 0, 8, 2, 0, 1, 5, 0)))
        self.assertFalse(table.select(self.source, self.role)[0])

    def test_conflict_and_collision_class(self):
        table = ActiveMaterialRoutes()
        self.observe(table, 1)
        self.observe(table, 2)
        self.observe(table, 3, route=(0xbb1a407d, (1,), None, b'native'))
        self.assertFalse(table.select(self.source, self.role)[0])
        table = ActiveMaterialRoutes()
        for model in (1, 2):
            self.observe(table, model, route=(0xeeda7df3, (), None, b'native'))
        self.assertFalse(table.select(self.source, self.role)[0])

    def test_role_is_canonical(self):
        a = (0, b'd', 32, 1, 3, 0, 0, ())
        b = (0, b'e', 48, 1, 3, 0, 0, (1,))
        self.assertEqual(mesh_roles([(0, (), (), [b, a, a])]),
                         {0: ((b'd', 32, False), (b'e', 48, True))})


if __name__ == '__main__':
    unittest.main()
