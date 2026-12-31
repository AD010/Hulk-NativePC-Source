from __future__ import annotations
import unittest
from generate_usa_native_class_catalog import Section,section_file_offset,bl
class Tests(unittest.TestCase):
 def test_pe_raw_offset(self):
  s=Section(".text",0xBAF523,0x1B2000,0xBAF600,0x1A6600)
  self.assertEqual(section_file_offset(s,0x82000000,0x824CC9B8),0x4C0FB8)
  self.assertNotEqual(0x4C0FB8,0x824CC9B8-0x82000000)
 def test_zero_fill(self):
  s=Section(".data",0x2000,0x1000,0x1000,0x400)
  with self.assertRaises(ValueError):section_file_offset(s,0x82000000,0x82002000)
 def test_bl_words(self):
  self.assertEqual(bl(0x48000009,0x1000),0x1008)
  self.assertIsNone(bl(0x81230010,0x824ED2F8))
  self.assertIsNone(bl(0x38E100C0,0x824F4E34))
if __name__=="__main__":unittest.main(verbosity=2)
