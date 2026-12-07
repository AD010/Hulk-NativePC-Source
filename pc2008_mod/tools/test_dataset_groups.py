"""Structural group insertion regression; mocked image gate only for small fixtures."""
import struct,unittest,zlib
from unittest.mock import patch
from pc_breakable_dataset_groups import expand_dataset_groups,authenticate_dataset_groups
from pc_breakable_dataset_binding import parse_dataset
from pc_breakable_model_binding import bind_dataset_aliases

class DatasetGroups(unittest.TestCase):
    def setUp(self):
        # Native index order is reversed by the dataset writer.
        self.index={'QuickDatas':{1:(4,3,0)},'Skeletons':{2:(4,2,0)},'Models':{3:(4,2,0)},'Havoks':{4:(4,1,0)},'HavokMopps':{5:(4,3,0)},'Animations':{6:(4,4,0)}}
        self.updated={**self.index,'QuickDatas':{1:(4,4,0)}}
        self.raw=self.dataset(b'one',[('Havoks',4,b'H'),('Models',3,b'MO'),('QuickDatas',1,b'old')]);self.key=zlib.crc32(b'ONE')
        self.witnesses=[(zlib.crc32(n.upper()),self.dataset(n,[('Animations',6,b'anim'),('HavokMopps',5,b'mop'),('Skeletons',2,b'sk')])) for n in (b'two',b'three')]
        self.add={('Animations',6):b'anim',('HavokMopps',5):b'mop',('Skeletons',2):b'sk'}
        self.mock=patch('pc_breakable_dataset_groups.authenticate_dataset_groups',return_value=True);self.mock.start();self.addCleanup(self.mock.stop)
    @staticmethod
    def dataset(name,groups):
        return bytes(9)+struct.pack('<I',len(groups))+name+b'\0'+b''.join(g.encode()+b'\0'+struct.pack('<4I',1,i,len(b),0)+b for g,i,b in groups)
    def expand(self,raw=None,missing=None,witnesses=None):
        return expand_dataset_groups(self.raw if raw is None else raw,self.key,self.index,{g for g,i in self.add} if missing is None else missing,self.witnesses if witnesses is None else witnesses,b'')
    def test_expand_and_populate(self):
        b=self.expand();self.assertEqual(struct.unpack_from('<I',b,9)[0],6)
        out,c,a=bind_dataset_aliases(b,self.key,self.index,self.updated,{1:(b'old',b'new!')},self.add,allow_rig_aliases=True)
        self.assertEqual(dict(c),{1:1});self.assertEqual(a,set(self.add));self.assertEqual([(g,i,out[p:p+n]) for g,i,_,p,n in parse_dataset(out,self.updated,self.key)],[('Animations',6,b'anim'),('HavokMopps',5,b'mop'),('Havoks',4,b'H'),('Models',3,b'MO'),('Skeletons',2,b'sk'),('QuickDatas',1,b'new!')])
    def test_mopp_default_denied(self):
        with self.assertRaises(ValueError):bind_dataset_aliases(self.expand(),self.key,self.index,self.updated,{1:(b'old',b'new!')},{('HavokMopps',5):b'mop'})
    def test_missing_witness(self):
        with self.assertRaises(ValueError):self.expand(witnesses=self.witnesses[:1])
    def test_duplicate_witness(self):
        with self.assertRaises(ValueError):self.expand(witnesses=self.witnesses[:1]*2)
    def test_conflicting_case(self):
        k,b=self.witnesses[1];w=[self.witnesses[0],(k,b.replace(b'Animations\0',b'animations\0'))]
        with self.assertRaises(ValueError):self.expand(witnesses=w)
    def test_existing_group(self):
        with self.assertRaises(ValueError):self.expand(missing={'Havoks'})
    def test_unknown_group(self):
        with self.assertRaises(ValueError):self.expand(missing={'Sounds'})
    def test_wrong_order(self):
        b=self.dataset(b'one',[('QuickDatas',1,b'old'),('Havoks',4,b'H')])
        with self.assertRaises(ValueError):self.expand(raw=b)
    def test_all_truncated_prefixes(self):
        for i in range(len(self.raw)):
            with self.assertRaises(ValueError):self.expand(raw=self.raw[:i])
    def test_invalid_image(self):
        self.assertFalse(authenticate_dataset_groups(b''))
        with patch('pc_breakable_dataset_groups.authenticate_dataset_groups',return_value=False):
            with self.assertRaises(ValueError):self.expand()
if __name__=='__main__':unittest.main()
