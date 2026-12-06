import unittest
from unittest.mock import patch
import numpy as np
from pc_breakable_white_color_layout import *


class WhiteColorTests(unittest.TestCase):
    def setUp(self):
        with patch('pc_breakable_white_color_layout.authenticate', return_value=True):
            self.r = WhiteColorLayout(b'unit fixture')
        self.route = (NATIVE_CLASS, (0,), None, bytes(49))
        self.mesh = (0, SOURCE_DECL, 36, 3, 3, 0, 0, ())
        self.native = (0, NATIVE_DECL, 48, 3, 3, 0, 0, ())
        self.prefix = (0, PREFIX, 32, 3, 3, 0, 0, ())
        self.a = [dict(class_id=SOURCE_CLASS, name=b'mat')]
        self.b = [dict(class_id=NATIVE_CLASS, name=b'mat')]

    @staticmethod
    def lanes(raw, mesh, endian, typ, n, off):
        return np.full((mesh[3], n), raw, dtype=np.uint32)

    def witness(self):
        for k in range(3):
            self.r.observe_model(k, [self.mesh], [self.native], self.a, self.b, 0xffffffff, 0x3f800000, self.lanes, lambda a,b:self.route)
            for c in CODEC_CLASSES:
                self.r.observe_codec(k,c,NATIVE_CLASS,self.prefix,self.native,True,OPS)

    def select(self, raw=0xffffffff, mesh=None):
        return self.r.select(SOURCE_CLASS, self.mesh if mesh is None else mesh, self.route, raw, self.lanes)

    def test_full_consensus(self):
        self.witness(); self.assertEqual(self.select(),LAYOUT)

    def test_nonwhite_and_wrong_decl(self):
        self.witness(); self.assertIsNone(self.select(0xfffffffe)); self.assertIsNone(self.select(mesh=self.prefix))

    def test_native_color_or_uv_conflict(self):
        self.witness(); self.r.observe_model(9,[self.mesh],[self.native],self.a,self.b,0xffffffff,0,self.lanes,lambda a,b:self.route)
        self.assertIsNone(self.select())

    def test_codec_conflict(self):
        self.witness(); self.r.observe_codec(9,next(iter(CODEC_CLASSES)),NATIVE_CLASS,self.prefix,self.native,True,None)
        self.assertIsNone(self.select())

    def test_missing_witness(self):
        self.assertIsNone(self.select())

    def test_wrong_image(self):
        with self.assertRaises(ValueError): WhiteColorLayout(b'invalid')


if __name__ == '__main__': unittest.main()
