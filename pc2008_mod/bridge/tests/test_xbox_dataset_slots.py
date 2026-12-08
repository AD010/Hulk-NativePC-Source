import struct
import unittest
import zlib
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
from xbox_dataset_slots import decode_slot

NAME = b'ui'
KEY = zlib.crc32(NAME.upper())
INDEX = {'quickdatas': {17: (4, 9, 0)}}
BODY = b'QuickDatas\0' + struct.pack('>IIII',1,17,5,0) + b'12345'
HEAD = b'\x01\0\x01\0\0'+struct.pack('>I',1)+NAME+b'\0'


def plain():
    return struct.pack('>I',4+len(HEAD)+len(BODY))+HEAD+BODY


def packed():
    z = zlib.compressobj(wbits=-15)
    data = z.compress(BODY)+z.flush()
    h = struct.pack('<I5H3I2H',0x04034b50,0,0,8,0,0,0,len(data),len(BODY),0,0)
    return struct.pack('>I',4+len(HEAD))+HEAD+struct.pack('>I',len(h)+len(data))+h+data


class DatasetSlotTest(unittest.TestCase):
    def test_uncompressed_extent(self):
        p=plain()
        self.assertEqual(decode_slot(p,b'',INDEX,KEY)[1]['quickdatas'][17],b'12345')
        self.assertEqual(decode_slot(p[:-4],p[-4:]+b'\0'*8,INDEX,KEY)[2],
                         {'extended_bytes':4,'padding_bytes':0,'size_differences':[('quickdatas',17,9,5)]})
        for tail in (b'',p[-4:-1]):
            with self.assertRaises(ValueError): decode_slot(p[:-4],tail,INDEX,KEY)

    def test_compressed_tail(self):
        p=packed()
        for n in range(1,9):
            result=decode_slot(p[:-n],p[-n:]+b'\0'*8,INDEX,KEY)
            self.assertEqual(result[1]['quickdatas'][17],b'12345')
            self.assertEqual(result[2]['extended_bytes'],n)
            with self.assertRaises(ValueError): decode_slot(p[:-n],p[-n:-1],INDEX,KEY)
        for n in (1,4,178):
            self.assertEqual(decode_slot(p+b'\0'*n,b'',INDEX,KEY)[2]['padding_bytes'],n)
        with self.assertRaises(ValueError): decode_slot(p+b'\0'*4+b'X',b'',INDEX,KEY)

    def test_bounds_and_identity(self):
        p=plain()
        for index,key in (({},KEY),(INDEX,KEY^1),({'quickdatas':{}},KEY)):
            with self.assertRaises(ValueError): decode_slot(p,b'',index,key)
        with self.assertRaises(ValueError): decode_slot(p,b'\0'*4096,INDEX,KEY)
        with self.assertRaises(ValueError): decode_slot(p+b'X',b'',INDEX,KEY)

if __name__=='__main__': unittest.main()
