import unittest
from unittest.mock import patch
from pc_breakable_collision_single_mesh import CollisionSingleMeshRoutes, EXPECTED, SOURCE_KEY, NATIVE_KEY
from pc_breakable_collision_header_routes import SOURCE_COLLISION_CLASS, SOURCE_COLLISION_BODY

def words(k):return k[:3]+(0,)+k[3:]
def fixture():
    x=[dict(class_id=0x4d82b383,body=b'',ids=(),tail=b'',w=(0,)*8,name=b'visible'),
       dict(class_id=SOURCE_COLLISION_CLASS,body=SOURCE_COLLISION_BODY,ids=(),tail=b'',w=words(SOURCE_KEY),name=b'blinn1')]
    n=[dict(x[0],class_id=0x61d217b2),dict(x[1],class_id=EXPECTED[0],name=b'blinn3',w=words(NATIVE_KEY))]
    g=[(1,(),(),[(0,b'',32,4,6,0,0,())])]
    st=dict(blocks=1,primitive_bytes=42,primitives=6,offsets=6,branches=0,leaves=1,vertices=24,ranges=1,vectors=0)
    return x,n,g,st
class Tests(unittest.TestCase):
    def setUp(self):
        with patch('pc_breakable_collision_single_mesh.authenticate_split_reader',return_value=True),patch('pc_breakable_collision_single_mesh.authenticate_source',return_value=True):
            self.s=CollisionSingleMeshRoutes(b'',b'')
        self.x,self.n,self.g,self.st=fixture()
        self.add(1);self.add(2)
    def add(self,k,n=None,g=None,route=EXPECTED):
        self.s.observe(k,0,self.x,self.g,0,self.n if n is None else n,self.g if g is None else g,lambda a,b:route,self.st,self.st)
    def test_positive(self):
        self.assertEqual(self.s.select(0,self.x,self.g,self.st),({EXPECTED},{1,2}))
    def test_insufficient(self):
        del self.s.rows[2];self.assertFalse(self.s.select(0,self.x,self.g,self.st)[0])
    def test_duplicate(self):
        self.add(1);self.assertFalse(self.s.select(0,self.x,self.g,self.st)[0])
    def test_incompatible_native_route(self):
        self.add(3,route=None);self.assertFalse(self.s.select(0,self.x,self.g,self.st)[0])
    def test_wrong_native_header(self):
        n=[self.n[0],dict(self.n[1],w=(0,)*8)];self.add(3,n=n);self.assertFalse(self.s.select(0,self.x,self.g,self.st)[0])
    def test_native_draws_collision(self):
        g=[(1,(),(),[(1,b'',32,4,6,0,0,())])];self.add(3,g=g);self.assertFalse(self.s.select(0,self.x,self.g,self.st)[0])
    def test_target_collision_role(self):
        g=[(1,(),(),[(1,b'',32,4,6,0,0,())])];self.assertFalse(self.s.select(0,self.x,g,self.st)[0])
    def test_target_header_and_body(self):
        for kw in [dict(w=(0,)*8),dict(body=b'wrong'),dict(name=b'other')]:
            self.assertFalse(self.s.select(0,[self.x[0],dict(self.x[1],**kw)],self.g,self.st)[0])
    def test_target_stats(self):
        for f in self.st:
            self.assertFalse(self.s.select(0,self.x,self.g,dict(self.st,**{f:999}))[0])
    def test_original_identity(self):
        with self.assertRaises(ValueError):CollisionSingleMeshRoutes(b'',b'')
if __name__=='__main__':unittest.main()
