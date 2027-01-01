from __future__ import annotations
import unittest
from generate_usa_native_class_catalog import (
 Section,section_virtual_offset,section_file_offset,bl,
)

class Tests(unittest.TestCase):
 def test_pe_file_image_uses_pointer_to_raw_data(self):
  s=Section(".text",0xBAF523,0x1B2000,0xBAF600,0x1A6600)
  self.assertEqual(section_file_offset(s,0x82000000,0x824CC9B8),0x4C0FB8)
 def test_virtual_zero_fill_is_not_file_backed(self):
  s=Section(".data",0x2000,0x1000,0x1000,0x400)
  self.assertEqual(section_file_offset(s,0x82000000,0x82001000),0x400)
  with self.assertRaises(ValueError):section_file_offset(s,0x82000000,0x82002000)
  with self.assertRaises(ValueError):section_file_offset(s,0x82000000,0x82003000)

 def test_virtual_metadata_destination_can_reside_in_data_bss_zero_fill(self):
  s=Section(".data",0x2E5F9C,0xE10000,0x3DC00,0xDFE000)
  self.assertEqual(section_virtual_offset(s,0x82000000,0x82E4DC0C,4),0x3DC0C)
  self.assertEqual(s.virtual_end,0x10F5F9C)
  with self.assertRaisesRegex(ValueError,"not file-backed"):
   section_file_offset(s,0x82000000,0x82E4DC0C,4)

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
