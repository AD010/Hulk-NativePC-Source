import unittest
from unittest.mock import patch
from pc_breakable_collision_split_header import SplitHeaderCollisionRoutes, authenticate_split_reader
from pc_breakable_collision_header_routes import SOURCE_COLLISION_BODY, PC_COLLISION_CLASS
from pc_breakable_collision_inactive_uv import TAIL_A, TAIL_B


class SplitHeaderTests(unittest.TestCase):
    def setUp(self):
        self.a = dict(class_id=0x5dba1685, body=SOURCE_COLLISION_BODY, ids=(), tail=b'',
                      name=b'collision', w=(0,0,0xffffffff,1,0,1,0x40117,0))
        self.b = dict(self.a, class_id=PC_COLLISION_CLASS, tail=b'\0'*4+TAIL_A,
                      w=(0,0,0xffffffff,2,0,1,0x50117,0))

    def table(self):
        with patch('pc_breakable_collision_split_header.authenticate_split_reader', return_value=True):
            return SplitHeaderCollisionRoutes(b'fixture')

    def observe(self, t, model, a=None, b=None, sr=(), nr=()):
        t.observe(model, self.a if a is None else a, self.b if b is None else b, sr, nr)

    def test_consensus(self):
        t = self.table(); self.observe(t,1);self.observe(t,1)
        self.assertFalse(t.select(self.a,())[0])
        self.observe(t,2,b=dict(self.b,tail=b'\0'*4+TAIL_B))
        self.assertEqual(t.select(self.a,()),({(PC_COLLISION_CLASS,(),None,TAIL_A)},{1,2}))
        target=dict(self.a,name=b'collision2',w=(0,0,0xffffffff,3,0,1,0x40117,0))
        self.assertTrue(t.select(target,())[0])
        self.assertFalse(t.select(dict(target,w=(0,0,0xffffffff,3,0,1,0x40118,0)),())[0])
        self.assertFalse(t.select(target,((b'd',32,False),))[0])

    def test_conflicting_pairs(self):
        for b in (dict(self.b,w=(0,0,0xffffffff,2,0,1,0x50118,0)),
                  dict(self.b,w=(1,0,0xffffffff,2,0,1,0x50117,0)),
                  dict(self.b, class_id=0xbb1a407d),
                  dict(self.b, tail=b'\1\0\0\0'+TAIL_A),
                  dict(self.b, tail=b'\0'*4+TAIL_A[:-1]+b'\1')):
            t=self.table();self.observe(t,1);self.observe(t,2);self.observe(t,3,b=b)
            self.assertFalse(t.select(self.a,())[0])

    def test_rendered_name_veto(self):
        t=self.table();self.observe(t,1);self.observe(t,2)
        self.observe(t,3,nr=((b'd',32,False),))
        self.assertFalse(t.select(self.a,())[0])
        self.assertTrue(t.select(dict(self.a,name=b'collision2'),())[0])

    def test_require_delta_and_identity(self):
        self.assertFalse(authenticate_split_reader(b'invalid'))
        with self.assertRaises(ValueError): SplitHeaderCollisionRoutes(b'invalid')
        t=self.table();b=dict(self.b,w=self.a['w'])
        self.observe(t,1,b=b);self.observe(t,2,b=b)
        self.assertFalse(t.select(self.a,())[0])
        t=self.table();self.observe(t,1);self.observe(t,2,b=dict(self.b,name=b'other'))
        self.assertFalse(t.select(self.a,())[0])
        self.assertFalse(t.select(dict(self.a,body=b'invalid'),())[0])

if __name__=='__main__':unittest.main()
