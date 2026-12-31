from __future__ import annotations
import unittest
from generate_usa_native_class_catalog import Section,section_loaded_offset,bl

class Tests(unittest.TestCase):
 def test_loaded_va_uses_va_minus_image_base(self):
  s=Section(".text",0xBAF523,0x1B2000,0xBAF600,0x1A6600)
  self.assertEqual(section_loaded_offset(s,0x82000000,0x824CC9B8),0x4CC9B8)
 def test_virtual_zero_fill_is_part_of_loaded_section(self):
  s=Section(".data",0x2000,0x1000,0x1000,0x400)
  self.assertEqual(section_loaded_offset(s,0x82000000,0x82002000),0x2000)
  with self.assertRaises(ValueError):section_loaded_offset(s,0x82000000,0x82003000)
 def test_bl_words(self):
  self.assertEqual(bl(0x48000009,0x1000),0x1008)
  self.assertIsNone(bl(0x81230010,0x824ED2F8))
  self.assertIsNone(bl(0x38E100C0,0x824F4E34))

if __name__=="__main__":unittest.main(verbosity=2)
