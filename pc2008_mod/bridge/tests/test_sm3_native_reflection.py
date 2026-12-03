import struct
import sys
from pathlib import Path
import unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from sm3_native_reflection import reflect, pair_linkage, reflect_ctab


def tokens(*w):
    return struct.pack('<%dI'%len(w),*w)


def dcl(typ,number,usage,index=0,mask=15):
    return (0x0200001f,0x80000000|usage|(index<<16),
            0x80000000|((typ&7)<<28)|((typ&24)<<8)|(mask<<16)|number)


class ReflectionTests(unittest.TestCase):
    def test_dcl_linkage(self):
        vs=reflect(tokens(0xfffe0300,*dcl(6,0,0),*dcl(6,1,5,0,3),0xffff),1)
        ps=reflect(tokens(0xffff0300,*dcl(1,0,5,0,3),*dcl(17,0,0,0,3),0xffff),2)
        self.assertTrue(pair_linkage(vs,ps)['declaration_linkage'])
        self.assertEqual(ps['declarations'][1]['semantic'],'VPOS')
        bad=reflect(tokens(0xffff0300,*dcl(1,0,5,0,7),0xffff),2)
        self.assertEqual(pair_linkage(vs,bad)['missing_or_partial'],['TEXCOORD0'])
        bad=reflect(tokens(0xffff0300,*dcl(1,0,5,1,3),0xffff),2)
        self.assertFalse(pair_linkage(vs,bad)['declaration_linkage'])

    def test_ctab_array_register_extent(self):
        data=bytearray(112)
        struct.pack_into('<7I',data,0,28,64,0xfffe0300,1,28,0,80)
        struct.pack_into('<I4H2I',data,28,88,2,21,3,0,48,0)
        struct.pack_into('<6HI',data,48,1,3,1,4,3,0,0)
        data[64:68]=b'FXC\0'; data[80:87]=b'vs_3_0\0';data[88:94]=b'Bones\0'
        self.assertEqual(reflect_ctab(bytes(data),1)['bindings'][0]['registers'],3)
        struct.pack_into('<H',data,34,255)
        with self.assertRaises(ValueError):reflect_ctab(bytes(data),1)


if __name__=='__main__':unittest.main()
