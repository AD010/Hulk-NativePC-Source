import unittest
from unittest.mock import patch
from pc_breakable_collision_family_routes import CollisionFamilyRoutes, authenticate_source
from pc_breakable_collision_header_routes import SOURCE_COLLISION_BODY, PC_COLLISION_CLASS
from pc_breakable_collision_inactive_uv import TAIL_A, TAIL_B


class CollisionFamilyTests(unittest.TestCase):
    def setUp(self):
        self.a = dict(class_id=0x5dba1685, body=SOURCE_COLLISION_BODY, ids=(), tail=b'',
                      name=b'collision_shape', w=(0,0,0xffffffff,1,0,1,0x40117,0))
        self.b = dict(self.a, class_id=PC_COLLISION_CLASS, tail=b'\0'*4+TAIL_A,
                      w=(0,0,0xffffffff,2,0,1,0x50117,0))

    def table(self):
        with patch('pc_breakable_collision_family_routes.authenticate_split_reader', return_value=True), \
             patch('pc_breakable_collision_family_routes.authenticate_source', return_value=True):
            return CollisionFamilyRoutes(b'pc', b'usa')

    def observe(self, t, model, a=None, b=None, sr=(), nr=()):
        t.observe(model, self.a if a is None else a, self.b if b is None else b, sr, nr)

    def filled(self):
        t = self.table()
        for model in (1,2): self.observe(t,model)
        for model in (3,4): self.observe(t,model,b=dict(self.b,tail=b'\0'*4+TAIL_B))
        return t

    def test_independent_both_bodies(self):
        t=self.table()
        for model in (1,1,2): self.observe(t,model)
        self.observe(t,3,b=dict(self.b,tail=b'\0'*4+TAIL_B))
        self.assertFalse(t.select(self.a,())[0])
        self.observe(t,4,b=dict(self.b,tail=b'\0'*4+TAIL_B))
        target=dict(self.a,name=b'Collision_box',w=(0,0,0xffffffff,42,0,1,0x50000,9))
        self.assertEqual(t.select(target,()),({(PC_COLLISION_CLASS,(),None,TAIL_A)},{1,2,3,4}))

    def test_incompatible_observation_veto(self):
        for b in (dict(self.b,w=(0,0,0xfffffff8,2,0,1,0x50117,0)),
                  dict(self.b,class_id=0xbb1a407d),
                  dict(self.b,tail=b'\1\0\0\0'+TAIL_A),
                  dict(self.b,tail=b'\0'*4+TAIL_A[:-1]+b'\1')):
            t=self.filled();self.observe(t,5,b=b)
            self.assertFalse(t.select(self.a,())[0])

    def test_scope_and_rendered_name(self):
        t=self.filled()
        for a in (dict(self.a,name=b'blinn3'),dict(self.a,body=b'other'),
                  dict(self.a,w=(0,0,0xfffffff0,1,0,1,0x40117,0)),
                  dict(self.a,w=(0,0,0xffffffff,1,0,2,0x40117,0))):
            self.assertFalse(t.select(a,())[0])
        self.assertFalse(t.select(self.a,((b'd',32,False),))[0])
        self.observe(t,5,nr=((b'd',32,False),))
        self.assertFalse(t.select(self.a,())[0])
        self.assertTrue(t.select(dict(self.a,name=b'collision2'),())[0])

    def test_authentication(self):
        self.assertFalse(authenticate_source(b'invalid'))
        with self.assertRaises(ValueError): CollisionFamilyRoutes(b'invalid',b'invalid')


if __name__ == '__main__':
    unittest.main()
