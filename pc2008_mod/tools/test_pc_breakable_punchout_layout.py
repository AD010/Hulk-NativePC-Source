import unittest
from unittest.mock import patch
import numpy as np
from pc_breakable_punchout_layout import *

class PunchoutLayoutTests(unittest.TestCase):
    def setUp(self):
        with patch('pc_breakable_punchout_layout.authenticate',return_value=True):self.t=PunchoutLayout(b'fixture')
        self.s=(0,SOURCE_DECL,32,3,3,0,0,())
        self.n=(0,NATIVE_DECL,48,3,3,0,0,())
        self.a=[dict(class_id=SOURCE_CLASS,name=b'blinn1')]
        self.b=[dict(class_id=NATIVE_CLASS,name=b'blinn1')]
        self.rt=(NATIVE_CLASS,(0,),None,b'original')
    def model(self,i,n=None,ones=True):
        self.t.observe_model(i,[self.s],[self.n if n is None else n],self.a,self.b,b'',lambda *args:np.full((3,4),0x3f800000 if ones else 0,dtype='u4'),lambda *args:self.rt)
    def populate(self):
        for i in range(3):self.model(i+1)
        for c in CODEC_CLASSES:
            for i in (4,5):self.t.observe_codec(i,c,NATIVE_CLASS,self.s,self.n,True,OPS)
    def test_two_independent_codec_families(self):
        self.populate();self.assertEqual(self.t.select(SOURCE_CLASS,self.s,self.rt),(LAYOUT,{1,2,3}))
        self.t.codec_observations.pop(next(iter(CODEC_CLASSES)))
        self.assertEqual(self.t.select(SOURCE_CLASS,self.s,self.rt),(None,set()))
    def test_native_disagreement_veto(self):
        self.populate();self.model(4,ones=False)
        self.assertIsNone(self.t.select(SOURCE_CLASS,self.s,self.rt)[0])
    def test_codec_disagreement_veto(self):
        self.populate();self.t.observe_codec(6,next(iter(CODEC_CLASSES)),NATIVE_CLASS,self.s,self.n,True,None)
        self.assertIsNone(self.t.select(SOURCE_CLASS,self.s,self.rt)[0])
    def test_no_cross_class_or_palette(self):
        self.populate()
        for c,m,rt in ((1,self.s,self.rt),(SOURCE_CLASS,(*self.s[:7],(1,)),self.rt),(SOURCE_CLASS,self.s,(NATIVE_CLASS,(1,),None,b'original')),(SOURCE_CLASS,(0,SOURCE_DECL,33,*self.s[3:]),self.rt)):
            self.assertIsNone(self.t.select(c,m,rt)[0])
    def test_authentication(self):
        self.assertFalse(authenticate(b''))
        with self.assertRaises(ValueError):PunchoutLayout(b'bad')

if __name__=='__main__':unittest.main()
