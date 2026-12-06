import unittest
from collections import defaultdict
from unittest.mock import patch
import struct
from pc_breakable_specular_projection import SpecularProjection,ctab,programs,RIGID,EFFECTS

class ProjectionTests(unittest.TestCase):
    def setUp(self):
        self.p=SpecularProjection.__new__(SpecularProjection)
        self.p.rows={};self.p.observations=defaultdict(list)
        self.role=((b'decl',32,False),)
        self.route=(RIGID,(0,),None,bytes(49))
        self.native={'class_id':RIGID,'name':b'mat','ids':(22,), 'tail':bytes(53)}
        self.source_names={0x4d82b383:(5,6,7,8)};self.native_names={RIGID:(5,9)}
    def row(self,k,scalar=1,header=0,name=b'mat'):
        tail=struct.pack('>5I',1,1,1,scalar,1)
        a=dict(class_id=0x4d82b383,body=struct.pack('>3I4I',5,7,4,11,12,13,14)+tail,name=name,w=(0,0,0,0,0,0,header,0,0,123,0),ids=(11,12,13,14),tail=tail)
        self.p.rows[k,0]=(a['class_id'],a['w'][9],a['body']);return a
    def observe(self,k,scalar,header=0,route=True,br=None):
        a=self.row(k,scalar,header)
        b=self.native if route else dict(self.native,ids=(12,))
        self.p.observe(k,0,a,b,self.role,self.role if br is None else br,self.source_names,self.native_names)
    def fill(self):
        for k,s in [(1,2),(2,3),(3,2)]:self.observe(k,s)
    def test_unconsumed_numeric_variation(self):
        self.fill();a=self.row(9,999)
        self.assertEqual(self.p.select(9,0,a,self.role)[1],self.route)
    def test_semantic_texture_conflict(self):
        self.fill();self.observe(4,3,route=False)
        self.assertIsNone(self.p.select(9,0,self.row(9),self.role))
    def test_missing_active_role(self):
        self.fill();self.observe(4,3,br=())
        self.assertIsNone(self.p.select(9,0,self.row(9),self.role))
    def test_independent_ids(self):
        for s in (1,2,3):self.observe(1,s)
        self.assertIsNone(self.p.select(9,0,self.row(9),self.role))
    def test_distinct_values(self):
        for k in (1,2,3):self.observe(k,1)
        self.assertIsNone(self.p.select(9,0,self.row(9),self.role))
    def test_header_scoped_route(self):
        self.fill();self.observe(4,3,header=7,route=False)
        self.assertEqual(self.p.select(9,0,self.row(9),self.role)[0],(62,))
        self.assertIsNone(self.p.select(10,0,self.row(10,header=7),self.role))
    def test_wrong_body(self):
        self.fill();a=self.row(9);a['body']+=b'x'
        with self.assertRaises(ValueError):self.p.select(9,0,a,self.role)
    def test_unknown_class_and_role(self):
        self.fill();a=self.row(9)
        self.assertIsNone(self.p.select(9,0,dict(a,class_id=0),self.role))
        self.assertIsNone(self.p.select(9,0,a,()))
    def test_wrong_original_image(self):
        with self.assertRaises(ValueError):SpecularProjection(b'x',b'x',{},b'x')
    def test_native_ctab_extent(self):
        header=struct.pack('<7I',28,0,0xfffe0200,0,0,0,0)
        p=struct.pack('<II',0xfffe0200,(8<<16)|0xfffe)+b'CTAB'+header
        self.assertEqual(ctab(p,True,'<'),{})
        with self.assertRaises(ValueError):ctab(p[:-1],True,'<')
        with self.assertRaises(ValueError):ctab(p,False,'<')
    def test_original_effect_pins_are_distinct(self):
        self.assertEqual(len({v[0] for v in EFFECTS.values()}),len(EFFECTS))
        self.assertEqual(len({v[1] for v in EFFECTS.values()}),len(EFFECTS))

if __name__=='__main__':unittest.main()
