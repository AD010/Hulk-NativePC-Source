import struct
import unittest
import zlib
from pc_breakable_dataset_binding import parse_dataset,replace_dataset

class BindingTests(unittest.TestCase):
    def setUp(self):
        self.key=zlib.crc32(b'LEVEL')
        self.raw=bytes(9)+struct.pack('<I',2)+b'level\0QuickDatas\0'+struct.pack('<I',2)+struct.pack('<III',1,3,0)+b'old'+struct.pack('<III',2,4,0)+b'keep'+b'Models\0'+struct.pack('<I',1)+struct.pack('<III',1,3,0)+b'abc'
        self.old={'QuickDatas':{1:(0,3,0),2:(0,4,0)},'Models':{1:(0,3,0)}}
        self.new={'QuickDatas':{1:(0,5,0),2:(0,4,0)},'Models':{1:(0,3,0)}}
    def test_extent_change(self):
        out,counts=replace_dataset(self.raw,self.key,self.old,self.new,{1:(b'old',b'newer')})
        self.assertEqual(counts,{1:1});self.assertEqual(len(out),len(self.raw)+2)
        self.assertTrue(out.endswith(b'abc'));self.assertEqual(len(parse_dataset(out,self.new,self.key)),3)
    def test_same_size(self):
        out,counts=replace_dataset(self.raw,self.key,self.old,self.old,{1:(b'old',b'new')});self.assertEqual(out,self.raw.replace(b'old',b'new'));self.assertEqual(counts,{1:1})
    def test_no_change(self):
        self.assertEqual(replace_dataset(self.raw,self.key,self.old,self.old,{}),(self.raw,{}))
    def test_wrong_old(self):
        with self.assertRaises(ValueError):replace_dataset(self.raw,self.key,self.old,self.new,{1:(b'bad',b'newer')})
    def test_wrong_size(self):
        with self.assertRaises(ValueError):replace_dataset(self.raw,self.key,self.old,self.old,{1:(b'old',b'newer')})
    def test_unrelated_extent(self):
        with self.assertRaises(ValueError):replace_dataset(self.raw,self.key,self.old,{'QuickDatas':self.new['QuickDatas'],'Models':{1:(0,4,0)}},{1:(b'old',b'newer')})
    def test_truncation(self):
        for n in range(len(self.raw)):
            with self.assertRaises(ValueError):parse_dataset(self.raw[:n],self.old,self.key)
    def test_wrong_key(self):
        with self.assertRaises(ValueError):parse_dataset(self.raw,self.old,self.key^1)
    def test_duplicate(self):
        bad=bytearray(self.raw);p=parse_dataset(self.raw,self.old,self.key)[1][2];struct.pack_into('<I',bad,p,1)
        with self.assertRaises(ValueError):parse_dataset(bytes(bad),self.old,self.key)
    def test_no_op_identity(self):
        with self.assertRaises(ValueError):replace_dataset(self.raw,self.key,self.old,self.old,{1:(b'old',b'old')})

if __name__=='__main__':unittest.main()
