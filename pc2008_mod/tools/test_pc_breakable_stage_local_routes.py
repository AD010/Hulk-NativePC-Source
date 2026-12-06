import unittest
from pc_breakable_stage_local_routes import StageLocalRoutes, exact_material, stage_siblings


class StageLocalTest(unittest.TestCase):
    def setUp(self):
        self.a={'name':b'Surface','class_id':7,'body':b'original','ids':(13,17),
                'tail':b'', 'w':(0,0,0xffffffff,0,0,1,0,0,0,0)}
        self.b=dict(self.a)
        self.c={'name':b'Surface','class_id':9,'ids':(23,), 'tail':bytes(53)}
        self.role=((b'declaration',32,False),)
        self.r=StageLocalRoutes.__new__(StageLocalRoutes)
        self.r.siblings={1:{2}}
        self.r.source_names={7:(100,200)}
        self.r.native_names={9:(200,)}
        self.pairs={2:([self.b],[self.c],{0:self.role},{0:self.role})}

    def select(self):
        return self.r.select(1,self.a,self.role,self.pairs)

    def test_exact_source_sibling(self):
        self.assertEqual(self.select(),((56,),(9,(1,),None,bytes(49)),{2}))

    def test_word3_only(self):
        self.b['w']=(*self.b['w'][:3],123,*self.b['w'][4:])
        self.assertIsNotNone(self.select())

    def test_wrong_header(self):
        self.b['w']=(*self.b['w'][:6],5,*self.b['w'][7:])
        self.assertIsNone(self.select())

    def test_wrong_payload(self):
        self.b['body']=b'different'
        self.assertIsNone(self.select())

    def test_not_sibling(self):
        self.r.siblings={1:{3}}
        self.assertIsNone(self.select())

    def test_no_native_role(self):
        self.pairs[2][3][0]=()
        self.assertIsNone(self.select())

    def test_ambiguous_native(self):
        self.pairs[2][1].append(dict(self.c))
        self.assertIsNone(self.select())

    def test_conflicting_texture_semantics(self):
        self.c['ids']=(13,)
        self.assertIsNone(self.select())

    def test_conflicting_siblings(self):
        self.r.siblings[1].add(3)
        c=dict(self.c,tail=bytes(52)+b'\1')
        self.pairs[3]=([self.b],[c],{0:self.role},{0:self.role})
        self.assertIsNone(self.select())

    def test_invalid_catalog(self):
        with self.assertRaises(ValueError):stage_siblings(b'HSM3BST1',set())


if __name__=='__main__':unittest.main()
