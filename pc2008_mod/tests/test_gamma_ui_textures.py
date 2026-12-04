"""Gamma fetch flags change sampling, not tiled texel storage."""
from pathlib import Path
import math
import struct
import sys
import unittest
import zlib

import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'bridge'/'tools'))
from stage_pc_gamma_ui_textures import decode, offsets


def scalar(x,y,pitch):
    # Independent scalar form of the 2D tiled 4-byte address equation.
    macro=((y//32)*(pitch//32)+x//32)*256
    micro=((y//2)%8*8+x%8)*4
    v=macro+micro
    return ((v//256)*4096+((v//32)%8)*256+((v//16)%2)*32+
            (v%16)+((y//16)%2)*2048+((x//8)%4^((y//8)%2)*2)*64+(y%2)*16)


def fixture(sign=0xfe,swizzle=0xc14):
    w,h=37,19;pitch,rows=64,32;name=b'ui_gamma_fixture';key=zlib.crc32(name.upper())
    storage=bytearray(pitch*rows*4);pixels=bytearray()
    for y in range(h):
        for x in range(w):
            value=bytes((x*3%256,y*7%256,(x+y)*2%256,(x*11+y)%256))
            at=scalar(x,y,pitch);storage[at:at+4]=value;pixels.extend(value)
    size=len(storage)
    meta=struct.pack('>B2If2IB2I',1,w,h,math.sqrt(w*h),1,size,0,size+56,size+52)
    desc=struct.pack('>13I',3,1,0,0,0,0xffff0000,0xffff0000,0x80000000|((pitch//32)<<22)|sign,6,(w-1)|((h-1)<<13),swizzle,0,0xa00)
    return b'LFXT'+name+b'\0'+meta+storage+desc,key,bytes(pixels)


class GammaUITextures(unittest.TestCase):
    def test_tiled_addresses_match_scalar(self):
        for w,h,pitch in ((32,32,32),(37,19,64),(65,66,96)):
            expected=np.array([[scalar(x,y,pitch)//4 for x in range(w)] for y in range(h)])
            np.testing.assert_array_equal(offsets(w,h,pitch),expected)

    def test_encoded_channels_and_alpha_preserved(self):
        raw,k,pixels=fixture();name,txfl,report=decode(raw,k)
        self.assertEqual(name,b'ui_gamma_fixture')
        self.assertEqual(txfl[txfl.index(b'DDS ')+128:],pixels)
        self.assertEqual(report['fetch_signs'],[3,3,3,0]);self.assertTrue(report['alpha_linear'])

    def test_reject_other_sign_swizzle_truncation(self):
        for sign,swizzle in ((2,0xc14),(0x3fe,0xc14),(0xfe,0xd10)):
            raw,k,_=fixture(sign,swizzle)
            with self.assertRaises(ValueError):decode(raw,k)
        raw,k,_=fixture()
        with self.assertRaises(ValueError):decode(raw[:-1],k)
        with self.assertRaises(ValueError):decode(raw,k^1)


if __name__=='__main__':unittest.main()
