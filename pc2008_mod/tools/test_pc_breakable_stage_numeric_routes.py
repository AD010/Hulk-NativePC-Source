import unittest
from collections import defaultdict
from pc_breakable_stage_numeric_routes import NamedIndependentNumericRoutes,key
from pc_breakable_observed_numeric_routes import NATIVE_CLASS

class NumericTest(unittest.TestCase):
    def setUp(self):
        self.a={'name':b'Target','class_id':0x4d82b383,'body':bytes(12),
                'ids':(1,2,3,4),'tail':bytes(20),'w':(0,0,0xffffffff,0,0,1,0,0,0,44)}
        self.role=((b'declaration',32,False),)
        self.b={'name':b'Target'}
        self.route=(NATIVE_CLASS,(0,),None,bytes(49))
        self.r=NamedIndependentNumericRoutes.__new__(NamedIndependentNumericRoutes)
        self.r.rows={(i,0):(self.a['class_id'],44,self.a['tail']) for i in (1,2,3,4)}
        self.r.observations=defaultdict(list)
        for i in (1,2,3):
            a=dict(self.a)
            if i==3:a['tail']=bytes(19)+b'\1';self.r.rows[i,0]=(a['class_id'],44,a['tail'])
            self.r.observe(i,0,a,self.b,self.role,self.role,self.route)
    def select(self):return self.r.select(4,0,self.a,self.role)
    def test_independent_header(self):
        self.a['w']=(*self.a['w'][:6],327959,*self.a['w'][7:])
        self.assertEqual(self.select(),((52,),self.route,{1,2,3}))
    def test_unseen_scalar(self):
        self.a['tail']=bytes(19)+b'\2';self.r.rows[4,0]=(self.a['class_id'],44,self.a['tail'])
        self.assertIsNone(self.select())
    def test_veto(self):
        self.r.observe(4,0,self.a,self.b,self.role,(),self.route)
        self.assertIsNone(self.select())
    def test_single_source(self):
        self.r.observations[key(self.a,self.role)]=[(1,self.route,bytes(8))]*3
        self.assertIsNone(self.select())
    def test_original_identity(self):
        self.a['w']=(*self.a['w'][:9],99)
        with self.assertRaises(ValueError):self.select()

if __name__=='__main__':unittest.main()
