import unittest
from unittest.mock import patch
import numpy as np
from pc_breakable_dock_layout import *

class DockLayoutTest(unittest.TestCase):
    def setUp(self):
        with patch('pc_breakable_dock_layout.authenticate',return_value=True):self.d=DockLayout(b'fixture')
        self.s=(0,SOURCE_DECL,32,3,3,0,0,());self.n=(0,NATIVE_DECL,48,3,3,0,0,())
        self.sm=[dict(class_id=SOURCE_CLASS,name=b'Mat')];self.nm=[dict(class_id=NATIVE_CLASS,name=b'Mat')]
        self.r=(NATIVE_CLASS,(0,),None,bytes(49))
    @staticmethod
    def lanes(raw,mesh,e,typ,n,off):return np.full((mesh[3],n),raw,dtype=np.uint32)
    def fill(self):
        self.d.observe_native(1,[self.n]*61,self.nm,0x3f800000,self.lanes)
        for k in range(4):
            self.d.observe_pair(k,[self.s],[self.n],self.sm,self.nm,0x3f800000,self.lanes,lambda a,b:self.r)
            for c in CODEC_CLASSES:self.d.observe_codec(k,c,0xbb1a407d,self.s,self.n,OPS)
    def select(self):return self.d.select(SOURCE_CLASS,self.s,self.r)
    def test_full(self):self.fill();self.assertEqual(self.select(),LAYOUT)
    def test_missing(self):self.assertIsNone(self.select())
    def test_conflict(self):
        self.fill();self.d.observe_pair(5,[self.s],[self.n],self.sm,self.nm,0x3f800000,self.lanes,lambda a,b:None);self.assertIsNone(self.select())
    def test_wrong_codec(self):
        self.fill();self.d.observe_codec(9,next(iter(CODEC_CLASSES)),0xbb1a407d,self.s,self.n,None);self.assertIsNone(self.select())
    def test_palette(self):self.fill();self.assertIsNone(self.d.select(SOURCE_CLASS,self.s[:-1]+((1,),),self.r))
    def test_wrong_native_count(self):self.fill();self.d.observe_native(5,[self.n],self.nm,0x3f800000,self.lanes);self.assertIsNone(self.select())
    def test_wrong_image(self):
        with self.assertRaises(ValueError):DockLayout(b'wrong')

if __name__=='__main__':unittest.main()
