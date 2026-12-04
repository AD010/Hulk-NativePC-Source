"""Block-level regression independent of any Windows runtime."""
import struct
import unittest
from stage_pc_hd_bc1_rgb import bc3_rgb_to_opaque_bc1, opaque_bc1, colors
import numpy as np

class Bc1Rgb(unittest.TestCase):
    def block(self,a,b,codes):
        return bytes(8)+struct.pack('<HHI',a,b,codes)
    def test_normal(self):
        src=self.block(0xffff,0x0000,0xe4e4e4e4)
        r,s,e=bc3_rgb_to_opaque_bc1(src)
        self.assertEqual((r,s,e),(src[8:],0,0))
    def test_reversed(self):
        src=self.block(0x0000,0xffff,0xe4e4e4e4)
        r,s,e=bc3_rgb_to_opaque_bc1(src)
        self.assertEqual((s,e),(1,0))
        self.assertEqual(struct.unpack('<HHI',r),(0xffff,0,0xb1b1b1b1))
        self.assertTrue(opaque_bc1(4,4,r))
    def test_equal(self):
        src=self.block(0x1234,0x1234,0xffffffff)
        r,s,e=bc3_rgb_to_opaque_bc1(src)
        self.assertEqual((s,e),(0,1))
        self.assertEqual(struct.unpack('<HHI',r),(0x1234,0x1234,0))
        self.assertTrue(opaque_bc1(4,4,r))
    def test_random(self):
        raw=np.random.default_rng(2008).integers(0,256,16384,dtype='u1').tobytes()
        result,_,_=bc3_rgb_to_opaque_bc1(raw)
        self.assertEqual(len(result),len(raw)//2)
        self.assertTrue(opaque_bc1(128,128,result))
    def test_crop(self):
        raw=struct.pack('<HHI',0,1,3<<2)
        self.assertTrue(opaque_bc1(1,1,raw));self.assertFalse(opaque_bc1(2,1,raw))
    def test_extent(self):
        for raw in (b'',bytes(15),bytes(17)):
            with self.assertRaises(ValueError):bc3_rgb_to_opaque_bc1(raw)

if __name__=='__main__':unittest.main()
