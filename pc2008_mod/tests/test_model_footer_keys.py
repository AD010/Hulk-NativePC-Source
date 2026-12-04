"""Validate counted opaque key lanes without altering other model fields."""
import struct
import unittest
from test_model_footer_codec import fixture
from model_footer_keys import split, convert


def keyed(order, values):
    raw=fixture(order)
    return raw[:64]+struct.pack(order+f'{len(values)+1}I',len(values),*values)+raw[68:]


class KeyedModelFooter(unittest.TestCase):
    def test_exact_typed_roundtrip(self):
        values=(0x12345678,0x80000000,0xffffffff,0,0x12345678)
        pc=keyed('<',values);xb=keyed('>',values)
        self.assertEqual(convert(xb,'>','<'),pc)
        self.assertEqual(convert(pc,'<','>'),xb)
        self.assertEqual(split(pc,'<')[:2],(fixture('<'),values))

    def test_reject_extent_and_nonempty_trailer(self):
        raw=keyed('<',(42,43))
        for bad in (raw[:-1],raw+b'\0',raw[:64]+struct.pack('<I',3)+raw[68:],
                    raw[:-4]+struct.pack('<I',1),fixture('<')):
            with self.assertRaises(ValueError):split(bad,'<')

    def test_reject_invalid_base_fields(self):
        raw=keyed('>',(42,43))
        for at,value in ((24,b'\0'*4),(48,b'\x04'),(84,struct.pack('>H',124))):
            bad=raw[:at]+value+raw[at+len(value):]
            with self.assertRaises(ValueError):convert(bad,'>','<')


if __name__=='__main__':unittest.main()
