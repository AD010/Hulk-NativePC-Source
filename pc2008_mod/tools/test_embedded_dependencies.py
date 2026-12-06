import struct,unittest,zlib
from pc_breakable_embedded_dependencies import complete_dependencies

class TestEmbeddedDependencies(unittest.TestCase):
    def setUp(self):
        self.name=b'level';self.key=zlib.crc32(self.name.upper())
        self.qd=b'QD';self.dep=b'MODEL';self.havok=b'HAVOK';self.old=b'OLD'
        self.index={'QuickDatas':{1:(4,2,0)},'Models':{2:(4,5,0),4:(9,3,0)},'Havoks':{3:(4,5,0)}}
        self.expected={1:self.qd};self.required={1:{('Models',2),('Havoks',3)}};self.resources={('Models',2):self.dep,('Havoks',3):self.havok}
    def make(self,groups):
        return bytes(9)+struct.pack('<I',len(groups))+self.name+b'\0'+b''.join(g.encode()+b'\0'+struct.pack('<I',len(rows))+b''.join(struct.pack('<III',i,len(v),0)+v for i,v in rows) for g,rows in groups)
    def run_case(self,raw,**kw):
        return complete_dependencies(raw,self.key,kw.get('index',self.index),kw.get('expected',self.expected),kw.get('required',self.required),kw.get('resources',self.resources))
    def test_add_and_idempotent(self):
        raw=self.make([('QuickDatas',[(1,self.qd)]),('Models',[(4,self.old)]),('Havoks',[])])
        out,inserted,matched=self.run_case(raw);self.assertEqual(inserted,set(self.resources));self.assertEqual(matched,{1})
        self.assertEqual(out,self.make([('QuickDatas',[(1,self.qd)]),('Models',[(4,self.old),(2,self.dep)]),('Havoks',[(3,self.havok)])]))
        self.assertEqual(self.run_case(out),(out,set(),{1}))
    def test_no_qd(self):
        raw=self.make([('Models',[(4,self.old)]),('Havoks',[])])
        self.assertEqual(self.run_case(raw),(raw,set(),set()))
    def test_wrong_qd(self):
        raw=self.make([('QuickDatas',[(1,b'XX')]),('Models',[]),('Havoks',[])])
        with self.assertRaises(ValueError):self.run_case(raw)
    def test_bad_existing_dep(self):
        raw=self.make([('QuickDatas',[(1,self.qd)]),('Models',[(2,b'WRONG')]),('Havoks',[])])
        with self.assertRaises(ValueError):self.run_case(raw)
    def test_missing_group(self):
        raw=self.make([('QuickDatas',[(1,self.qd)]),('Models',[])])
        with self.assertRaises(ValueError):self.run_case(raw)
    def test_bad_authority(self):
        raw=self.make([('QuickDatas',[(1,self.qd)]),('Models',[]),('Havoks',[])])
        for args in ({'resources':{}},{'resources':{**self.resources,('Models',2):b'bad'}},{'required':{}},{'required':{1:{('Models',99)}}},{'required':{1:{('QuickDatas',1)}}}):
            with self.assertRaises(ValueError):self.run_case(raw,**args)
    def test_truncations(self):
        raw=self.make([('QuickDatas',[(1,self.qd)]),('Models',[]),('Havoks',[])])
        for n in range(len(raw)):
            with self.assertRaises(ValueError):self.run_case(raw[:n])
if __name__=='__main__':unittest.main()
