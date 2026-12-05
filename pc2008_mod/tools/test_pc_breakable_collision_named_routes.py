import unittest
from pc_breakable_collision_named_routes import CollisionNamedRoutes
from pc_breakable_collision_header_routes import SOURCE_COLLISION_BODY


class CollisionNamedTests(unittest.TestCase):
    def setUp(self):
        self.src = dict(class_id=0x5dba1685, body=SOURCE_COLLISION_BODY,
                        ids=(), tail=b'', name=b'blinn1', w=(0, 0, 7, 1, 0, 1, 5, 0))
        self.dst = dict(self.src, class_id=0xeeda7df3, tail=b'\0'*4+b'native')

    def observe(self, t, model, src=None, dst=None, source_role=(), native_role=()):
        t.observe(model, self.src if src is None else src,
                  self.dst if dst is None else dst, source_role, native_role)

    def test_three_independent_pairs(self):
        t = CollisionNamedRoutes()
        for model in (1, 1, 2): self.observe(t, model)
        self.assertFalse(t.select(self.src, ())[0])
        self.observe(t, 3)
        target = dict(self.src, name=b'BLINN1', w=(0,0,7,99,0,1,5,0))
        self.assertEqual(t.select(target, ()), ({(0xeeda7df3, (), None, b'native')}, {1,2,3}))
        self.assertFalse(t.select(dict(target, name=b'blinn2'), ())[0])
        self.assertFalse(t.select(dict(target, w=(0,0,8,99,0,1,5,0)), ())[0])

    def test_conflicting_same_name_veto(self):
        for dst in (dict(self.dst, class_id=3), dict(self.dst, ids=(99,)),
                    dict(self.dst, tail=b'\x01\0\0\0native'), dict(self.dst, tail=b'\0'*4+b'other')):
            t = CollisionNamedRoutes()
            for model in (1,2,3): self.observe(t, model)
            self.observe(t, 3, dst=dst)
            self.assertFalse(t.select(self.src, ())[0])

    def test_different_name_separate_not_a_witness(self):
        t = CollisionNamedRoutes()
        for model in (1,2,3): self.observe(t, model)
        self.observe(t, 4, src=dict(self.src, name=b'blinn2'), dst=dict(self.dst, name=b'blinn2', tail=b'\0'*4+b'other'))
        self.assertTrue(t.select(self.src, ())[0])
        self.assertFalse(t.select(dict(self.src, name=b'blinn2'), ())[0])

    def test_reject_header_or_role_mismatch(self):
        t = CollisionNamedRoutes()
        self.observe(t, 1)
        self.observe(t, 2, dst=dict(self.dst,w=(0,0,7,2,0,1,5,0)))
        self.observe(t, 3, dst=dict(self.dst,name=b'other'))
        self.observe(t, 4, native_role=((b'd',32,False),))
        self.observe(t, 5, source_role=((b'd',32,False),))
        self.assertFalse(t.select(self.src, ())[0])
        self.observe(t, 6);self.observe(t, 7)
        self.assertFalse(t.select(self.src, ((b'd',32,False),))[0])
        self.assertFalse(t.select(dict(self.src,body=b'unknown'), ())[0])


if __name__ == '__main__':
    unittest.main()
