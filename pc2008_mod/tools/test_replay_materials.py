import unittest
from stage_pc_breakable_replay_materials import material_key,original_surface_key,allowed,RIGID,COLLISION,SOURCE_COLLISION
from pc_breakable_specular_replay import SpecularReplay
class TestReplay(unittest.TestCase):
 def setUp(self):
  self.s={'class_id':0x4d82b383,'w':(0,0,0xffffffff,0x3f800000,0,1,0,0,0,0,0),'ids':(10,20),'body':b'header00', 'tail':b'parameters'}
  self.role=((b'decl',32,False),);self.source={0x4d82b383:(0xc73d1ca5,0xb70c80a5)};self.native={RIGID:(0xc73d1ca5,)};self.val=(RIGID,(0,),None,bytes(49))
 def test_header_float(self):
  k=material_key(self.s,self.role)
  for w in [0,0x80000000,0x3f000000,0x7f7fffff]:
   s={**self.s,'w':self.s['w'][:3]+(w,)+self.s['w'][4:]};self.assertEqual(k,material_key(s,self.role))
  for w in [0x7fc00000,0x7f800000,0xbf800000]:
   s={**self.s,'w':self.s['w'][:3]+(w,)+self.s['w'][4:]}
   with self.assertRaises(ValueError):material_key(s,self.role)
 def test_exact_fields(self):
  key=material_key(self.s,self.role)
  for i in (0,1,2,4,5,6,7):
   w=list(self.s['w']);w[i]^=1;self.assertNotEqual(key,material_key({**self.s,'w':tuple(w)},self.role))
  for field,value in [('tail',b'other'),('body',b'other000'),('ids',(10,)),('class_id',1)]:self.assertNotEqual(key,material_key({**self.s,field:value},self.role))
  self.assertNotEqual(key,material_key(self.s,()))
 def test_separate_surface_word(self):
  key=material_key(self.s,self.role,True);original=original_surface_key(self.s,self.role,RIGID)
  for i in (0,1,2,4,5,7):
   w=list(self.s['w']);w[i]^=1;other={**self.s,'w':tuple(w)}
   self.assertNotEqual(key,material_key(other,self.role,True));self.assertNotEqual(original,original_surface_key(other,self.role,RIGID))
  for x in (1,0x107,0x50117,0xffffffff):
   w=list(self.s['w']);w[6]=x;other={**self.s,'w':tuple(w)}
   self.assertEqual(key,material_key(other,self.role,True));self.assertNotEqual(original,original_surface_key(other,self.role,RIGID))
  self.assertNotEqual(original,original_surface_key(self.s,(),RIGID))
  self.assertNotEqual(original,original_surface_key(self.s,self.role,COLLISION))
 def test_semantic_route(self):
  check=lambda v,role=self.role:allowed(self.s,role,v,self.source,self.native)
  self.assertTrue(check(self.val));self.assertFalse(check(self.val,()))
  for v in [None,(RIGID,(1,),None,bytes(49)),(RIGID,(-1,),None,bytes(49)),(RIGID,(2,),None,bytes(49)),(RIGID,(0,1),None,bytes(49)),(RIGID,(0,),0,bytes(49)),(RIGID,(0,),None,bytes(48)),(0,(0,),None,bytes(49))]:self.assertFalse(check(v))
  self.assertFalse(allowed(self.s,self.role,self.val,{},self.native));self.assertFalse(allowed(self.s,self.role,self.val,self.source,{}))
 def test_collision(self):
  s={**self.s,'class_id':SOURCE_COLLISION,'ids':()};v=(COLLISION,(),None,bytes(49))
  self.assertTrue(allowed(s,(),v,{},{}));self.assertFalse(allowed(s,self.role,v,{},{}));self.assertFalse(allowed({**s,'ids':(1,)},(),v,{},{}));self.assertFalse(allowed(self.s,(),v,{},{}))
class TestSpecularReplay(unittest.TestCase):
 def setUp(self):
  class Projection:
   def verify(self,m,i,a):return a.get('authenticated',False)
  self.s={'authenticated':True,'name':b'Metal','class_id':0x4d82b383,'w':(0,0,0xffffffff,0x3f800000,0,1,0,0,0,0,0),'ids':(10,20),'body':b'header00','tail':b'a'}
  self.p={**self.s,'class_id':RIGID,'ids':(10,),'tail':bytes(53)}
  self.role=((b'decl',32,False),);self.native={RIGID:(0xc73d1ca5,)};self.source={0x4d82b383:(0xc73d1ca5,0xb70c80a5)}
  self.r=SpecularReplay(Projection(),self.source,self.native,allowed)
 def add(self,m,tail=b'a',**kw):
  self.r.observe(m,0,{**self.s,'tail':tail,**kw},self.p,self.role,self.role)
 def select(self,**kw):return self.r.select(100,0,{**self.s,**kw},self.role)
 def test_distinct_owners_and_values(self):
  self.add(1);self.add(1,b'b');self.add(2);self.assertIsNone(self.select());self.add(3,b'b')
  self.assertEqual(self.select(),((RIGID,(0,),None,bytes(49)),[1,2,3]))
  self.assertIsNone(self.select(authenticated=False));self.assertIsNone(self.select(body=b'header01'))
 def test_same_tail_rejected(self):
  for m in (1,2,3):self.add(m)
  self.assertIsNone(self.select())
 def test_conflict_and_header(self):
  self.add(1);self.add(2,b'b');self.add(3)
  self.assertIsNotNone(self.select())
  w=list(self.s['w']);w[4]=1
  self.assertIsNone(self.select(w=tuple(w)))
  self.r.observe(4,0,self.s,{**self.p,'name':b'Other'},self.role,self.role)
  self.assertEqual(self.select()[1],[1,2,3])
  self.r.observe(4,0,self.s,{**self.p,'ids':(20,)},self.role,self.role)
  self.assertIsNone(self.select())
from pc_breakable_collision_replay import select_replay
from pc_breakable_collision_inactive_uv import ROUTES,TAIL_A
from pc_breakable_collision_header_routes import SOURCE_COLLISION_BODY
class TestCollisionReplay(unittest.TestCase):
 def setUp(self):
  self.s={'class_id':SOURCE_COLLISION,'body':SOURCE_COLLISION_BODY,'ids':(),'tail':b''}
  self.owners={1,2};self.a=(COLLISION,(),None,TAIL_A)
 def test_two_inactive_bodies(self):
  self.assertEqual(select_replay(self.s,(),set(ROUTES),self.owners,set(ROUTES)),self.a)
  self.assertIsNone(select_replay(self.s,(),set(ROUTES),{1},set(ROUTES)))
  self.assertIsNone(select_replay(self.s,(),set(ROUTES),self.owners,set()))
  self.assertIsNone(select_replay(self.s,(),set(ROUTES),self.owners,{None}))
 def test_scope(self):
  for s,r in [(self.s,('visible',)),({**self.s,'body':b'bad'},()),({**self.s,'ids':(1,)},()),({**self.s,'tail':b'x'},()),({**self.s,'class_id':RIGID},())]:
   self.assertIsNone(select_replay(s,r,set(ROUTES),self.owners,set(ROUTES)))
 def test_unique_visible_route_and_veto(self):
  a=(RIGID,(0,),None,bytes(49));b=(RIGID,(1,),None,bytes(49))
  self.assertEqual(select_replay({},('visible',),{a},self.owners,{a}),a)
  self.assertEqual(select_replay({},('visible',),{a},self.owners,set()),a)
  self.assertIsNone(select_replay({},('visible',),{a},self.owners,{a,b}))
  self.assertIsNone(select_replay({},('visible',),{a,None},self.owners,set()))
if __name__=='__main__':unittest.main()
