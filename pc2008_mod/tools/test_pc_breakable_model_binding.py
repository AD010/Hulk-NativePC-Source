import struct
import unittest
import zlib
from pc_breakable_model_binding import rekey_model,remap_model_stages,bind_dataset_aliases,authenticate_model_binding
from pc_breakable_dataset_binding import parse_dataset

class RekeyTests(unittest.TestCase):
    def setUp(self):
        self.name=b'old_model';self.key=zlib.crc32(self.name.upper());self.raw=b'\x01'+bytes(5)+self.name+b'\0'+b'\0\x01\0\0\0'+b'opaque'
    def test_reversible_name(self):
        key,raw=rekey_model(self.raw,self.key,b'hulkpc_xbmodel_12345678')
        self.assertEqual(rekey_model(raw,key,self.name),(self.key,self.raw))
        self.assertEqual(raw[raw.index(b'\0',6)+1:],self.raw[self.raw.index(b'\0',6)+1:])
    def test_invalid_identity(self):
        with self.assertRaises(ValueError):rekey_model(self.raw,self.key^1,b'new')
    def test_invalid_prefix(self):
        with self.assertRaises(ValueError):rekey_model(bytes(6)+self.raw[6:],self.key,b'new')
    def test_invalid_name(self):
        for name in (b'',b'\0',b'x'*240,self.name):
            with self.assertRaises(ValueError):rekey_model(self.raw,self.key,name)
    def test_invalid_original_extent(self):
        with self.assertRaises(ValueError):rekey_model(self.raw[:8],self.key,b'new')
    def test_invalid_image(self):self.assertFalse(authenticate_model_binding(b'fake'))

class StageTests(unittest.TestCase):
    # Only synthetic typed-parser fixtures in unit tests; actual corpus
    # separately verifies original schema, full bytes, and relocation graph.
    def setUp(self):
        self.raw=bytearray(256);struct.pack_into('<II',self.raw,116,1,1);struct.pack_into('<II',self.raw,208,2,2)
        self.old={'Models':{1:None,2:None},'Havoks':{1:None,2:None}}
        self.new={'Models':{1:None,2:None,3:None,4:None},'Havoks':{1:None,2:None}}
        self.schemas={'Stage':((44,b'model',b'&u32',False),)}
    def convert(self,raw,e,t,g,s):
        refs={(name,struct.unpack_from('<I',raw,p+delta)[0]) for p in (116,208) for name,delta in (('Models',0),('Havoks',4))}
        if any(k not in g[n] for n,k in refs):raise ValueError('missing reference')
        return raw,refs,{'Stage':2}
    def envelope(self,raw,e):return None,None,{0:1,92:1},lambda _:b'xStage'
    def remap(self,aliases):return remap_model_stages(bytes(self.raw),aliases,self.old,self.new,self.schemas,self.convert,self.envelope,b'x')
    def test_model_only(self):
        a,changes=self.remap({1:3,2:4});expected=bytearray(self.raw);struct.pack_into('<I',expected,116,3);struct.pack_into('<I',expected,208,4)
        self.assertEqual(a,expected);self.assertEqual(changes,[(116,1,3),(208,2,4)])
    def test_no_change(self):self.assertEqual(self.remap({}),(bytes(self.raw),[]))
    def test_bad_alias(self):
        for mapping in ({1:1},{1:2},{1:5},{1:3,2:3},{1:0}):
            with self.assertRaises(ValueError):self.remap(mapping)
    def test_wrong_schema(self):
        self.schemas['Stage']=((48,b'model',b'&u32',False),)
        with self.assertRaises(ValueError):self.remap({1:3})
    def test_bad_graph(self):
        with self.assertRaises(ValueError):remap_model_stages(bytes(self.raw),{1:3},self.old,self.new,self.schemas,lambda *args:(args[0],{('Models',1),('Models',2)},{'Stage':2}),self.envelope,b'x')

class DatasetTests(unittest.TestCase):
    def setUp(self):
        self.key=zlib.crc32(b'DATA');self.old={'QuickDatas':{1:(4,3,0)},'Models':{2:(4,2,0)},'Havoks':{3:(4,1,0)}}
        self.new={'QuickDatas':{1:(4,4,0)},'Models':{2:(4,2,0),4:(8,3,0)},'Havoks':{3:(4,1,0),5:(8,2,0)}}
        self.raw=bytes(9)+struct.pack('<I',3)+b'data\0'+b'QuickDatas\0'+struct.pack('<4I',1,1,3,0)+b'old'+b'Models\0'+struct.pack('<4I',1,2,2,0)+b'pc'+b'Havoks\0'+struct.pack('<4I',1,3,1,0)+b'H'
        self.rep={1:(b'old',b'new!')};self.add={('Models',4):b'xbo',('Havoks',5):b'hk'}
    def bind(self):return bind_dataset_aliases(self.raw,self.key,self.old,self.new,self.rep,self.add)
    def test_all_payloads(self):
        b,c,a=self.bind();self.assertEqual(dict(c),{1:1});self.assertEqual(a,set(self.add));r=parse_dataset(b,self.new,self.key)
        self.assertEqual([(g,k,b[at:at+n]) for g,k,_,at,n in r],[('QuickDatas',1,b'new!'),('Models',2,b'pc'),('Models',4,b'xbo'),('Havoks',3,b'H'),('Havoks',5,b'hk')])
    def test_wrong_old_qd(self):
        self.rep[1]=(b'BAD',b'new!')
        with self.assertRaises(ValueError):self.bind()
    def test_wrong_extent(self):
        self.add['Models',4]=b'X'
        with self.assertRaises(ValueError):self.bind()
    def test_existing_embedded_collision(self):
        self.add['Models',2]=b'pc'
        with self.assertRaises(ValueError):self.bind()
    def test_missing_group(self):
        self.raw=self.raw[:self.raw.index(b'Havoks\0')];self.raw=self.raw[:9]+struct.pack('<I',2)+self.raw[13:]
        with self.assertRaises(ValueError):self.bind()
    def test_no_qd_replacement(self):
        self.rep={};self.new['QuickDatas']=self.old['QuickDatas']
        with self.assertRaises(ValueError):self.bind()
    def test_prior_global_alias(self):
        self.old['Havoks'][5]=self.new['Havoks'][5];self.assertEqual(self.bind()[2],set(self.add))
    def test_prior_global_alias_offset_changed(self):
        self.old['Havoks'][5]=(9,2,0)
        with self.assertRaises(ValueError):self.bind()
    def test_no_changes(self):
        self.rep={};self.add={};self.new=self.old
        self.assertEqual(self.bind(),(self.raw,{},set()))
    def test_truncated(self):
        self.raw=self.raw[:-1]
        with self.assertRaises(ValueError):self.bind()

if __name__=='__main__':unittest.main()
