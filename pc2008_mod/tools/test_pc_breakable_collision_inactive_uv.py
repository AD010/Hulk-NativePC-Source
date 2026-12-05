import unittest
from unittest.mock import patch
from pc_breakable_collision_inactive_uv import (InactiveCollisionUVRoutes,
    TAIL_A, TAIL_B, PC_COLLISION_CLASS, authenticate_pc_image)
from pc_breakable_collision_header_routes import SOURCE_COLLISION_BODY


class InactiveUVTests(unittest.TestCase):
    def setUp(self):
        self.source = dict(class_id=0x5dba1685, body=SOURCE_COLLISION_BODY,
                           ids=(), tail=b'', name=b'blinn2',
                           w=(0,0,0xffffffff,0x3cf00000,0,1,0x50117,0))
        self.native = dict(self.source, class_id=PC_COLLISION_CLASS, tail=b'\0'*4+TAIL_A)

    def table(self):
        with patch('pc_breakable_collision_inactive_uv.authenticate_pc_image', return_value=True):
            return InactiveCollisionUVRoutes(b'fixture')

    def observe(self, t, model, tail=TAIL_A, src=None, dst=None, sr=(), nr=()):
        t.observe(model, self.source if src is None else src,
                  dict(self.native, tail=b'\0'*4+tail) if dst is None else dst, sr, nr)

    def test_exact_inactive_pair(self):
        # Native tail offsets exclude the extra texture u32. The only
        # differences are UVScale.y's two high bytes and atlas count Y.
        self.assertEqual(len(TAIL_A),49)
        self.assertEqual([i for i,(a,b) in enumerate(zip(TAIL_A,TAIL_B)) if a!=b],[6,7,33])
        self.assertEqual(TAIL_A[-2:],b'\0\0')
        self.assertEqual(TAIL_B[-2:],b'\0\0')
        t=self.table();self.observe(t,1);self.observe(t,1,TAIL_B)
        self.assertFalse(t.select(self.source,())[0])
        self.observe(t,2)
        self.assertEqual(t.select(self.source,()),({(PC_COLLISION_CLASS,(),None,TAIL_A)},{1,2}))
        target=dict(self.source,name=b'other',w=(0,0,0xffffffff,123,0,1,0x50117,0))
        self.assertTrue(t.select(target,())[0])
        self.assertFalse(t.select(dict(target,w=(0,0,0xffffffff,123,0,1,0x50115,0)),())[0])

    def test_conflicting_or_active_fields_veto(self):
        for altered in (TAIL_A[:-2]+b'\1\0',TAIL_A[:-1]+b'\1',TAIL_A[:8]+b'\1'+TAIL_A[9:]):
            t=self.table();self.observe(t,1);self.observe(t,2,TAIL_B)
            self.observe(t,3,altered)
            self.assertFalse(t.select(self.source,())[0])
        for dst in (dict(self.native, class_id=3),dict(self.native,ids=(99,)),
                    dict(self.native,tail=b'\1\0\0\0'+TAIL_A)):
            t=self.table();self.observe(t,1);self.observe(t,2,TAIL_B)
            self.observe(t,3,dst=dst);self.assertFalse(t.select(self.source,())[0])

    def test_roles_and_pair_identity(self):
        t=self.table();self.observe(t,1);self.observe(t,2,TAIL_B,nr=((b'v',32,False),))
        self.observe(t,3,TAIL_B,dst=dict(self.native,tail=b'\0'*4+TAIL_B,name=b'other'))
        self.observe(t,4,TAIL_B,dst=dict(self.native,tail=b'\0'*4+TAIL_B,w=(0,0,0xffffffff,1,0,1,0x50117,0)))
        self.assertFalse(t.select(self.source,())[0])
        self.observe(t,5,TAIL_B)
        self.assertFalse(t.select(self.source,((b'v',32,False),))[0])
        self.assertFalse(t.select(dict(self.source,body=b'invalid'),())[0])
        self.assertFalse(t.select(dict(self.source,ids=(1,)),())[0])

    def test_image_gate_and_single_body(self):
        self.assertFalse(authenticate_pc_image(b'not an exe'))
        with self.assertRaises(ValueError): InactiveCollisionUVRoutes(b'not an exe')
        t=self.table();self.observe(t,1);self.observe(t,2)
        self.assertFalse(t.select(self.source,())[0])


if __name__=='__main__': unittest.main()
