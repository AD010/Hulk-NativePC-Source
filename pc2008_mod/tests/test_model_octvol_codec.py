"""Whole footer regression with EOctVol and independent variable arrays."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from model_octvol_codec import HEADER, convert, graph


def fixture(order,width=35,channels=30):
    bounds=struct.pack(order+'6f',-0.,-2.,-3.,4.,5.,6.)
    prefix=bounds*2+bytes(8)+struct.pack(order+'I',0x1701)
    body=struct.pack(order+'2IHIIHI',*HEADER)+bounds*2+struct.pack(order+'6I',width,channels,2,1,2,2*(width+1))
    body+=struct.pack(order+'3H2B',1,0,1,1,255)
    body+=struct.pack(order+'4HI4HI',0,0,0,0,0,1,0,0,0,width+1)+bytes(range(width+1))*2+struct.pack(order+'BI',0xb7,0)
    suffix=struct.pack(order+'5I',1,0xdeadbeef,1,0x12345678,1)+bounds
    suffix+=struct.pack(order+'H2I2f2BI4I',65535,0,0x8d61c755,0.,1000.,0,1,0,0x5abad902,1,0,0)
    return prefix+body+suffix


class ModelOctVol(unittest.TestCase):
    def test_typed_wire_roundtrip(self):
        for w,c in ((35,30),(12,12)):
            xb=fixture('>',w,c);pc=fixture('<',w,c)
            converted,stats=convert(xb,'>','<')
            self.assertEqual(converted,pc)
            self.assertEqual(convert(pc,'<','>'),(xb,stats))
            self.assertEqual(stats['octvol_samples'],2)

    def test_reject_invalid_sample_offset(self):
        raw=bytearray(fixture('>'));struct.pack_into('>I',raw,156+8+12+8,0)
        with self.assertRaises(ValueError):graph(raw,'>','<')

    def test_reject_unknown_coefficient_format_and_truncated_footer(self):
        raw=bytearray(fixture('>'));struct.pack_into('>I',raw,132,99)
        with self.assertRaises(ValueError):convert(raw,'>','<')
        with self.assertRaises(ValueError):convert(fixture('>')[:-1],'>','<')


if __name__=='__main__':unittest.main()
