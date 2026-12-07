"""Focused synthetic regressions for explicit embedded rig/animation aliases."""
import struct,unittest,zlib
from pc_breakable_model_binding import bind_dataset_aliases
from pc_breakable_dataset_binding import parse_dataset

class RigBinding(unittest.TestCase):
    def setUp(self):
        self.key=zlib.crc32(b'DATA');self.old={'QuickDatas':{1:(4,3,0)},'Models':{2:(4,2,0)},'Havoks':{3:(4,1,0)},'Skeletons':{6:(4,2,0),7:(8,3,0)},'Animations':{8:(4,2,0),9:(8,3,0)}}
        self.new={**self.old,'QuickDatas':{1:(4,4,0)},'Models':{2:(4,2,0),4:(8,3,0)}}
        self.raw=bytes(9)+struct.pack('<I',5)+b'data\0'+b''.join(g.encode()+b'\0'+struct.pack('<4I',1,k,len(v),0)+v for g,k,v in [('QuickDatas',1,b'old'),('Models',2,b'pc'),('Havoks',3,b'H'),('Skeletons',6,b'sk'),('Animations',8,b'an')])
        self.rep={1:(b'old',b'new!')};self.add={('Models',4):b'xbo',('Skeletons',7):b'rig',('Animations',9):b'ani'}
    def bind(self,**kw):return bind_dataset_aliases(self.raw,self.key,self.old,self.new,self.rep,self.add,**kw)
    def test_rig_opt_in(self):
        b,c,a=self.bind(allow_rig_aliases=True);self.assertEqual(dict(c),{1:1});self.assertEqual(a,set(self.add));r=parse_dataset(b,self.new,self.key)
        self.assertEqual([(g,k,b[at:at+n]) for g,k,_,at,n in r],[('QuickDatas',1,b'new!'),('Models',2,b'pc'),('Models',4,b'xbo'),('Havoks',3,b'H'),('Skeletons',6,b'sk'),('Skeletons',7,b'rig'),('Animations',8,b'an'),('Animations',9,b'ani')])
    def test_default_rejects_rig(self):
        with self.assertRaises(ValueError):self.bind()
    def test_missing_rig_group(self):
        self.raw=self.raw[:self.raw.index(b'Animations\0')];self.raw=self.raw[:9]+struct.pack('<I',4)+self.raw[13:]
        with self.assertRaises(ValueError):self.bind(allow_rig_aliases=True)
    def test_invalid_rig_extent(self):
        self.add['Skeletons',7]=b'X'
        with self.assertRaises(ValueError):self.bind(allow_rig_aliases=True)
    def test_existing_rig_collision(self):
        self.add['Skeletons',6]=b'sk'
        with self.assertRaises(ValueError):self.bind(allow_rig_aliases=True)
    def test_moved_rig_identity(self):
        self.new['Skeletons']={**self.old['Skeletons'],7:(9,3,0)}
        with self.assertRaises(ValueError):self.bind(allow_rig_aliases=True)
    def test_invalid_group(self):
        self.old['Sounds']={10:(4,1,0)};self.new['Sounds']=self.old['Sounds'];self.add['Sounds',10]=b'x'
        with self.assertRaises(ValueError):self.bind(allow_rig_aliases=True)
    def test_non_boolean_optin(self):
        with self.assertRaises(ValueError):self.bind(allow_rig_aliases='yes')
if __name__=='__main__':unittest.main()
