import unittest
from unittest.mock import patch
from pc_breakable_collision_only_model import CollisionOnlyModelRoutes, model_shape
from pc_breakable_collision_family_routes import FAMILY
from pc_breakable_collision_header_routes import SOURCE_COLLISION_CLASS, SOURCE_COLLISION_BODY
from pc_breakable_collision_inactive_uv import ROUTES, TAIL_A

def surface():
    return dict(class_id=SOURCE_COLLISION_CLASS,body=SOURCE_COLLISION_BODY,
                ids=(),tail=b'',w=(0,0,0xffffffff,0,0,1,256,0),name=b'collision')
def shape():
    return [(1,[],(),[])]
def stats():
    return dict(blocks=1,primitives=1,branches=0,leaves=1,offsets=0,ranges=1,vertices=3,vectors=0)
def selector():
    with patch('pc_breakable_collision_only_model.authenticate_split_reader',return_value=True), patch('pc_breakable_collision_only_model.authenticate_source',return_value=True):
        return CollisionOnlyModelRoutes(b'',b'')
class CollisionOnlyTest(unittest.TestCase):
    def setUp(self):
        self.s=selector()
        routes=sorted(ROUTES)
        for i in range(3):
            rt=routes[i%len(routes)]
            self.s.observe(i+1,0,[surface()],shape(),0,[surface()],shape(),lambda a,b:rt,stats(),stats())
    def selected(self,kind=0,surfaces=None,groups=None,st=None):
        return self.s.select(kind,[surface()] if surfaces is None else surfaces,shape() if groups is None else groups,stats() if st is None else st)[0]
    def test_positive(self):
        self.assertEqual(len(self.selected()),1)
        self.assertEqual(next(iter(self.selected()))[-1],TAIL_A)
    def test_mesh_or_multiple_surfaces_rejected(self):
        self.assertFalse(self.selected(groups=[(1,[],(),[object()])]))
        self.assertFalse(self.selected(surfaces=[surface(),surface()]))
        self.assertFalse(self.selected(kind=1))
    def test_footer_rejected(self):
        for field in stats():
            bad=stats();bad[field]=999
            self.assertFalse(self.selected(st=bad),field)
    def test_conflicting_native_render(self):
        self.s.observe(4,0,[surface()],shape(),0,[surface()],[(1,[],(),[object()])],lambda a,b:None,stats(),{})
        self.assertFalse(self.selected())
    def test_header_conflict(self):
        bad=surface();bad['w']=(1,)+bad['w'][1:]
        self.s.observe(4,0,[surface()],shape(),0,[bad],shape(),lambda a,b:next(iter(ROUTES)),stats(),stats())
        self.assertFalse(self.selected())
    def test_duplicate_model_not_independent(self):
        self.s.observe(1,0,[surface()],shape(),0,[surface()],shape(),lambda a,b:next(iter(ROUTES)),stats(),stats())
        self.assertFalse(self.selected())
    def test_no_matching_physical_witness(self):
        for rr in self.s.rows.values():
            rt,ok,x,y=rr[0]
            rr[0]=(rt,ok,dict(x,primitives=2),y)
        self.assertFalse(self.selected())
    def test_wrong_source_family(self):
        bad=surface();bad['body']=b'wrong'
        self.assertFalse(self.selected(surfaces=[bad]))
    def test_original_identity(self):
        with self.assertRaises(ValueError):CollisionOnlyModelRoutes(b'',b'')
if __name__=='__main__':unittest.main()
