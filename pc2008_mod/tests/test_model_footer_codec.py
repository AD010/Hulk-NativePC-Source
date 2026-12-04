"""Typed footer conversion preserves flags, signed zero and unaligned scalars."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from model_footer_codec import inspect,convert


def fixture(order):
    bounds=struct.pack(order+'6f',-0.0,-2.,-3.,4.,5.,6.)
    return bounds*2+b'\x01\x01'+bytes(26)+struct.pack(order+'H',123)+bytes(8)+struct.pack(order+'2f',10000.,1000.)+b'\0\x01\0\0\0\0'+struct.pack(order+'4I',0x5abad902,1,0,0)


class SimpleModelFooter(unittest.TestCase):
    def test_exact_both_directions(self):
        pc=fixture('<');xb=fixture('>');self.assertEqual(len(pc),116)
        self.assertEqual(convert(pc,'<','>'),xb);self.assertEqual(convert(xb,'>','<'),pc)
        self.assertEqual(convert(pc,'<','<'),pc)
        self.assertEqual(inspect(pc,'<')['scalars'],(10000.,1000.))

    def test_reject_nonempty_trailer_and_wrong_extent(self):
        raw=fixture('<')
        for bad in (raw[:-1],raw+b'\0',raw[:108]+struct.pack('<I',1)+raw[112:]):
            with self.assertRaises(ValueError):convert(bad,'<','>')

    def test_reject_inconsistent_bounds_flags_and_index(self):
        raw=fixture('<')
        for at,value in ((24,b'\0\0\0\0'),(48,b'\0'),(76,struct.pack('<H',124)),(86,struct.pack('<f',float('inf')))):
            with self.assertRaises(ValueError):inspect(raw[:at]+value+raw[at+len(value):],'<')


if __name__=='__main__':unittest.main()
