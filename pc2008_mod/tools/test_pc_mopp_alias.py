"""Portable envelope and identity tests; original corpus exercised by generator."""
import struct,unittest,zlib
from pc_mopp_alias import rekey,MAGIC

class TestMoppAlias(unittest.TestCase):
    def setUp(self):
        self.name=b'original_mopp';self.key=zlib.crc32(self.name.upper())
        p=bytearray(96);p[:8]=MAGIC;struct.pack_into('<II',p,8,self.key,5);p[16:20]=b'\x04\x01\x00\x01';p[40:64]=b'Havok-5.1.0-r1\0'+b'\xff'*9;p[64:]=bytes(range(32))
        self.payload=self.name+b'\0'+struct.pack('<I',len(p))+p;self.mark=len(self.name)+5
    def test_reversible(self):
        k,p=rekey(self.payload,self.key,b'hulkpc_xbmopp_01020304')
        self.assertEqual(rekey(p,k,self.name),(self.key,self.payload))
        self.assertEqual(p[p.find(MAGIC)+12:],self.payload[self.mark+12:])
    def test_wrong_identity(self):
        with self.assertRaises(ValueError):rekey(self.payload,self.key^1,b'new')
    def test_same_key(self):
        with self.assertRaises(ValueError):rekey(self.payload,self.key,self.name.upper())
    def test_invalid_names(self):
        for name in (b'',b'a'*129,b'bad\0name',b'\xff',b'\n'):
            with self.subTest(name=name),self.assertRaises(ValueError):rekey(self.payload,self.key,name)
    def test_bad_packfile_header(self):
        for i in (self.mark-4,self.mark,self.mark+8,self.mark+12,self.mark+17,self.mark+40):
            p=bytearray(self.payload);p[i]^=1
            with self.subTest(i=i),self.assertRaises(ValueError):rekey(bytes(p),self.key,b'new')
    def test_truncation(self):
        for n in range(len(self.payload)):
            with self.subTest(n=n),self.assertRaises(ValueError):rekey(self.payload[:n],self.key,b'new')
    def test_type(self):
        with self.assertRaises(ValueError):rekey(bytearray(self.payload),self.key,b'new')
        with self.assertRaises(ValueError):rekey(self.payload,self.key,'new')

if __name__=='__main__':unittest.main()
