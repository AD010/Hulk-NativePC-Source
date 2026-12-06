import unittest
from unittest.mock import patch
from pc_breakable_split_material_routes import SplitMaterialRoutes

class SplitMaterialRoutesTest(unittest.TestCase):
    def setUp(self):
        with patch('pc_breakable_split_material_routes.authenticate_split_reader',return_value=True):
            self.routes=SplitMaterialRoutes(b'unit fixture')
        self.a={'w':(0,0,7,13,0,1,2,3),'name':b'mat','class_id':1,'body':bytes(16),'ids':(9,),'tail':bytes(4)}
        self.b={**self.a,'w':(0,0,7,33,0,1,12,5),'class_id':2}
        self.role=((b'decl',32,False),);self.native_role=((b'pcdecl',48,False),)
        self.route=(2,(0,),None,bytes(49))
    def observe(self,model=1,route=None):
        self.routes.observe(model,self.a,self.b,self.role,self.native_role,route)
    def admit(self):
        self.observe(1,self.route);self.observe(2,self.route)
    def test_two_models(self):
        self.admit();self.assertEqual(self.routes.select(self.a,self.role),(20,{self.route},{1,2}))
    def test_same_model_not_two(self):
        self.observe(1,self.route);self.observe(1,self.route);self.assertFalse(self.routes.select(self.a,self.role)[1])
    def test_bad_header_veto(self):
        self.admit();self.b['w']=(9,*self.b['w'][1:]);self.observe(3,self.route);self.assertFalse(self.routes.select(self.a,self.role)[1])
    def test_failed_route_veto(self):
        self.admit();self.observe(3,None);self.assertFalse(self.routes.select(self.a,self.role)[1])
    def test_conflict_veto(self):
        self.admit();self.observe(3,(4,(0,),None,bytes(49)));self.assertFalse(self.routes.select(self.a,self.role)[1])
    def test_role_isolation(self):
        self.admit();self.assertFalse(self.routes.select(self.a,())[1])
    def test_unknown_binary(self):
        with self.assertRaises(ValueError):SplitMaterialRoutes(b'fake')

if __name__=='__main__':unittest.main()
