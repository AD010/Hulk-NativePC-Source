from __future__ import annotations
import unittest
from generate_usa_native_class_catalog import (
 Section,section_virtual_offset,basefile_offset,bl,
)

class Tests(unittest.TestCase):
 def test_xex_guest_va_uses_base_relative_basefile_offset(self):
  s=Section(".text",0xBAF523,0x1B2000,0xBAF600,0x1A6600)
  va=0x824CC9B8
  self.assertEqual(basefile_offset(bytes(0x1000000),0x82000000,va),0x4CC9B8)
  self.assertNotEqual(basefile_offset(bytes(0x1000000),0x82000000,va),s.raw_ptr+(va-0x821B2000))
 def test_virtual_zero_fill_remains_addressable_in_decompressed_xex_basefile(self):
  s=Section(".data",0x2000,0x1000,0x1000,0x400)
  va=0x82002000
  self.assertEqual(section_virtual_offset(s,0x82000000,va),0x1000)
  self.assertEqual(basefile_offset(bytes(0x3000),0x82000000,va),0x2000)
  self.assertNotEqual(basefile_offset(bytes(0x3000),0x82000000,va),s.raw_ptr+(va-(0x82000000+s.rva)))
  with self.assertRaises(ValueError):section_virtual_offset(s,0x82000000,0x82003000)
  with self.assertRaises(ValueError):basefile_offset(bytes(0x3000),0x82000000,0x82003000)

 def test_xex_basefile_keeps_runtime_data_addresses_at_guest_offsets(self):
  s=Section(".data",0x2E5F9C,0xE10000,0x3DC00,0xDFE000)
  va=0x82E4DC0C
  self.assertEqual(section_virtual_offset(s,0x82000000,va,4),0x3DC0C)
  self.assertEqual(s.virtual_end,0x10F5F9C)
  self.assertEqual(basefile_offset(bytes(0x1200000),0x82000000,va,4),va-0x82000000)

 def test_virtual_metadata_destination_must_fit_entire_pointer(self):
  s=Section(".data",0x2000,0x1000,0x1000,0x400)
  self.assertEqual(section_virtual_offset(s,0x82000000,0x82002FFC,4),0x1FFC)
  with self.assertRaisesRegex(ValueError,"outside PE .data virtual bytes"):
   section_virtual_offset(s,0x82000000,0x82002FFD,4)

 def test_bl_words(self):
  self.assertEqual(bl(0x48000009,0x1000),0x1008)
  self.assertIsNone(bl(0x81230010,0x824ED2F8))
  self.assertIsNone(bl(0x38E100C0,0x824F4E34))

if __name__=="__main__":unittest.main(verbosity=2)
