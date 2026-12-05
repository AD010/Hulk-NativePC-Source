import unittest
import struct
from pc_breakable_vertex_uv2 import *
import numpy as np


def lanes(raw, mesh, e, dt, n, offset):
    dt = np.dtype(e + dt)
    return np.ndarray((mesh[3], n), dtype=dt, buffer=raw, offset=offset,
                      strides=(mesh[2], dt.itemsize))


def topo(raw, mesh, e):
    return lanes(raw, mesh, e, 'u4', 3, 0).astype('<u4').tobytes(), mesh[4]


class UV2Test(unittest.TestCase):
    def setUp(self):
        self.x = (0, SOURCE_DECL, 32, 3, 3, 0, 0, ())
        self.p = (0, NATIVE_DECL, 64, 3, 3, 0, 0, ())
        self.xraw = (struct.pack('>3f',1,2,3)+b'\0'*4+b'\x01\x02\x03\x04'+struct.pack('>4e',1,2,3,4)+b'\0'*4)*3
        self.praw = (struct.pack('<3f',1,2,3)+b'\x04\x03\x02\x01'+struct.pack('<4f',1,2,3,4)+struct.pack('<4f',1,1,1,1)+b'\0'*16)*3

    def observe(self,t,k,raw=None,native=None):
        t.observe(k,SOURCE_CLASS,NATIVE_CLASS,self.x,self.p if native is None else native,
                  self.xraw,self.praw if raw is None else raw,topo,lanes)

    def test_independent_pairs(self):
        t=RigidUV2Witness();self.observe(t,1);self.observe(t,1)
        self.assertIsNone(t.select(SOURCE_CLASS,NATIVE_CLASS,self.x))
        self.observe(t,2)
        self.assertEqual(t.select(SOURCE_CLASS,NATIVE_CLASS,self.x),LAYOUT)
        self.assertIsNone(t.select(SOURCE_CLASS+1,NATIVE_CLASS,self.x))
        self.assertIsNone(t.select(SOURCE_CLASS,NATIVE_CLASS+1,self.x))
        self.assertIsNone(t.select(SOURCE_CLASS,NATIVE_CLASS,self.x[:-1]+((1,),)))

    def test_any_wrong_field_veto(self):
        for offset in (0,12,18,32,48):
            t=RigidUV2Witness();self.observe(t,1);self.observe(t,2)
            raw=bytearray(self.praw);raw[offset]^=1 if offset!=18 else 0x40
            self.observe(t,3,bytes(raw))
            self.assertIsNone(t.select(SOURCE_CLASS,NATIVE_CLASS,self.x),offset)

    def test_negative_zero_veto(self):
        t=RigidUV2Witness();self.observe(t,1);self.observe(t,2)
        raw=bytearray(self.praw);raw[51]=0x80;self.observe(t,3,bytes(raw))
        self.assertIsNone(t.select(SOURCE_CLASS,NATIVE_CLASS,self.x))

    def test_other_declaration_veto(self):
        t=RigidUV2Witness();self.observe(t,1);self.observe(t,2)
        self.observe(t,3,native=self.p[:1]+(b'wrong',)+self.p[2:])
        self.assertIsNone(t.select(SOURCE_CLASS,NATIVE_CLASS,self.x))

    def test_expand(self):
        def prefix(raw, mesh, stride, ops):
            self.assertEqual((raw, mesh, stride, ops), (self.xraw, self.x, 48, OPS[:-1]))
            return b''.join(self.praw[i:i+48] for i in range(0,len(self.praw),64))
        self.assertEqual(expand_rigid_uv2(self.xraw,self.x,prefix),self.praw)
        with self.assertRaises(ValueError): expand_rigid_uv2(self.xraw,self.x,lambda *_: b'bad')
        with self.assertRaises(ValueError): expand_rigid_uv2(self.xraw,self.x[:-1]+((1,),),prefix)

if __name__=='__main__':unittest.main()
