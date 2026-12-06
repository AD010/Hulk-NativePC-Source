import unittest
from pc_breakable_cross_platform_stage_routes import *

class CrossStageTests(unittest.TestCase):
    def setUp(self):
        def row(model):
            r=[0]*23;r[11]=r[12]=model;return tuple(r)
        self.x=[row(5),row(7)];self.p=[row(5),row(8)]
    def test_pair(self):self.assertEqual(pair_stages(self.x,self.p),[(1,7,8)])
    def test_no_anchor(self):self.assertEqual(pair_stages(self.x,self.p[1:]),[])
    def test_control(self):
        r=list(self.p[1]);r[9]=1;self.p[1]=tuple(r);self.assertEqual(pair_stages(self.x,self.p),[])
    def test_havok(self):
        r=list(self.p[1]);r[12]=9;self.p[1]=tuple(r);self.assertEqual(pair_stages(self.x,self.p),[])
    def test_conflict(self):
        r=CrossPlatformStageRoutes.__new__(CrossPlatformStageRoutes);r.rows=defaultdict(list);route=((1,(),None,b''),)
        r.observe(1,0,7,8,route);self.assertIsNotNone(r.select(7,0));r.observe(2,0,7,8,None);self.assertIsNone(r.select(7,0))
    def test_invalid_archives(self):
        with self.assertRaises(ValueError):CrossPlatformStageRoutes(b'',b'',b'')

if __name__=='__main__':unittest.main()
