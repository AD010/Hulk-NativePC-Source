import struct, unittest,zlib
from pc_animation_codec import convert,UnsupportedEventGraph,authenticate
NAME=b'fixture_anim';KEY=zlib.crc32(NAME.upper())
def fixture(order,types=(),nested=0):
 p=lambda f,*a:struct.pack(order+f,*a)
 out=NAME+b'\0'+p('3I',30,2,1)+p('I',0x11223344)+p('4I',1,2,3,4)+p('I',1)+p('3I',5,6,7)+p('6I',*range(6))+p('I',1)+p('I',0xabcdef01)+p('I',33)+p('2I',0x01020304,0xdeadbeef)+p('3IB4I2B3I',*range(13))+p('I',len(types))
 for t in types:
  out+=p('20I',*range(19),t)
  if t in (0,2):out+=p('I',nested)
 return out
class TestAnim(unittest.TestCase):
 def test_roundtrip(self):
  for types in ((),(0,),(1,),(2,),(0,1,2)):
   a=fixture('>',types);b,info=convert(a,KEY,'>','<');self.assertEqual(b,fixture('<',types));self.assertEqual(convert(b,KEY,'<','>')[0],a);self.assertEqual(info['events'],len(types))
 def test_alias(self):
  name=b'hulkpc_xbanim_12345678';v=fixture('>');b,_=convert(v,KEY,'>','<',name);self.assertEqual(convert(b,zlib.crc32(name.upper()),'<','>',NAME)[0],v)
 def test_graph(self):
  for t in (0,2):
   with self.assertRaises(UnsupportedEventGraph):convert(fixture('>',(t,),1),KEY,'>','<')
 def test_truncated(self):
  v=fixture('>',(0,1,2))
  for n in range(len(v)):
   with self.assertRaises(ValueError):convert(v[:n],KEY,'>','<')
 def test_bad_fields(self):
  v=fixture('>')
  for b,k,e,t in [(v,0,'>','<'),(v,KEY,'<','>'),(v+b'\0',KEY,'>','<'),(v,KEY,'x','<')]:
   with self.assertRaises(ValueError):convert(b,k,e,t)
 def test_bad_names(self):
  for n in (b'',b'\0',b'\xff',b'a'*240):
   with self.assertRaises(ValueError):convert(fixture('>'),KEY,'>','<',n)
 def test_bad_image(self):self.assertFalse(authenticate(b''))
if __name__=='__main__':unittest.main()
