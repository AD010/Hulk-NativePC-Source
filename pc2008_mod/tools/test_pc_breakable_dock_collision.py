import copy
import unittest
from pc_breakable_dock_collision import *

class DockCollisionTests(unittest.TestCase):
    def setUp(self):
        def collision(flag,name):return dict(name=name,class_id=0x5dba1685,ids=(),tail=b'',body=bytes.fromhex('000000010000000000000000'),w=(0,0,0xffffffff,0,0,1,flag,0))
        a=dict(name=b'blinn10',class_id=0x09c92d4f,body=b'test',w=(0,2,0xffffffff,0,0,1,262144,0))
        g=[(1,(),(),[(0,)])];empty=[(-1,(),(),[])]
        self.target=(b'perimeter_docks_woodpiling',0,[a,collision(393495,b'blinn11')],g)
        self.sibling=(b'perimeter_docks_woodpiling_destroyed',0,[dict(a),collision(327959,b'blinn11')],g)
        self.source=(b'p_mis_storefrontspawner_collision',0,[collision(393495,b'blinn24')],empty)
        self.native=(self.source[0],0,[dict(class_id=PC_COLLISION_CLASS,ids=(),tail=bytes(4)+TAIL_B,w=(0,0,0xffffffff,0,0,1,459031,0))],empty)
        self.stages=(TARGET,SIBLING,0)
    def select(self):return scoped_route(self.target,self.sibling,self.source,self.native,self.stages)
    def test_exact_scope(self):self.assertEqual(self.select(),EXPECTED)
    def test_wrong_stage(self):self.stages=(TARGET,0,SIBLING);self.assertIsNone(self.select())
    def test_wrong_physical_flag(self):self.target[2][1]['w']=(0,0,0xffffffff,0,0,1,0,0);self.assertIsNone(self.select())
    def test_wrong_body(self):self.source[2][0]['body']=b'';self.assertIsNone(self.select())
    def test_wrong_native_tail(self):self.native[2][0]['tail']=bytes(53);self.assertIsNone(self.select())
    def test_wrong_render_use(self):self.target[3][0][3].append((1,));self.assertIsNone(self.select())
    def test_wrong_pins(self):
        with self.assertRaises(ValueError):DockCollisionRoute(b'',[],[],[])

if __name__=='__main__':unittest.main()
