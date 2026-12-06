import struct
import unittest
import zlib
from pc_breakable_havok_binding import MAGIC,rekey,remap_source_stages

class AliasTests(unittest.TestCase):
    def setUp(self):
        self.name=b'old_name';self.key=zlib.crc32(self.name.upper())
        self.pack=bytearray(64);self.pack[:8]=MAGIC
        struct.pack_into('<II',self.pack,8,self.key,5)
        self.pack[16:20]=b'\x04\x01\x00\x01'
        self.raw=bytes(6)+self.name+b'\0'+struct.pack('<I',len(self.pack))+b'\1'+self.pack
    def test_roundtrip(self):
        k,a=rekey(self.raw,self.key,b'new_name')
        self.assertEqual(rekey(a,k,self.name),(self.key,self.raw))
        self.assertEqual(a[a.find(MAGIC)+20:],self.raw[self.raw.find(MAGIC)+20:])
    def test_wrong_key(self):
        with self.assertRaises(ValueError):rekey(self.raw,self.key+1,b'new_name')
    def test_bad_name(self):
        for name in (b'',b'\0',b'x'*129,self.name):
            with self.assertRaises(ValueError):rekey(self.raw,self.key,name)
    def test_bad_layout(self):
        a=bytearray(self.raw);a[a.find(MAGIC)+17]=0
        with self.assertRaises(ValueError):rekey(bytes(a),self.key,b'new_name')
    def test_bad_extent(self):
        with self.assertRaises(ValueError):rekey(self.raw[:-1],self.key,b'new_name')
    def test_bad_packfile_key(self):
        a=bytearray(self.raw);a[a.find(MAGIC)+8]^=1
        with self.assertRaises(ValueError):rekey(bytes(a),self.key,b'new_name')

class StageTests(unittest.TestCase):
    # Synthetic fixture for typed routing only. Full corpus uses the real
    # authenticated QD parser and original schema tables.
    def setUp(self):
        self.raw=bytearray(256);self.raw[120:124]=struct.pack('<I',1)
        self.raw[212:216]=struct.pack('<I',2)
        self.raw[124:128]=struct.pack('<I',1) # unrelated equal-valued word
        self.old={'Havoks':{1:None,2:None}}
        self.new={'Havoks':{1:None,2:None,3:None}}
        self.schemas={'Stage':((48,b'havok',b'&u32',False),)}
    def convert(self,raw,e,t,g,s):
        refs={('Havoks',struct.unpack_from('<I',raw,p)[0]) for p in (120,212)}
        if any(k not in g[n] for n,k in refs):raise ValueError('missing reference')
        return raw,refs,{'Stage':2}
    def envelope(self,raw,e):return None,None,{0:1,92:1},lambda _:b'xStage'
    def remap(self,aliases):
        return remap_source_stages(bytes(self.raw),aliases,self.old,self.new,self.schemas,self.convert,self.envelope,b'x')
    def test_only_selected_lane(self):
        a,changes=self.remap({1:3})
        self.assertEqual(changes,[(120,1,3)])
        self.assertEqual(a[:120]+a[124:],bytes(self.raw[:120]+self.raw[124:]))
    def test_no_changes(self):self.assertEqual(self.remap({}),(bytes(self.raw),[]))
    def test_unknown_alias(self):
        with self.assertRaises(ValueError):self.remap({1:4})
    def test_identity_alias(self):
        with self.assertRaises(ValueError):self.remap({1:1})
    def test_wrong_schema(self):
        self.schemas['Stage']=((44,b'havok',b'&u32',False),)
        with self.assertRaises(ValueError):self.remap({1:3})
    def test_bad_graph(self):
        with self.assertRaises(ValueError):remap_source_stages(bytes(self.raw),{1:3},self.old,self.new,self.schemas,
          lambda *args:(args[0],{('Havoks',1),('Havoks',2)},{'Stage':2}),self.envelope,b'x')
if __name__=='__main__':unittest.main()
