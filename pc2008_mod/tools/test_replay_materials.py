import unittest
from stage_pc_breakable_replay_materials import material_key,original_surface_key,allowed,RIGID,COLLISION,SOURCE_COLLISION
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
if __name__=='__main__':unittest.main()
