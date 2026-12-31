from __future__ import annotations
import unittest
from audit_usa_pe_section_offsets import ppc_bl_target, section_file_offset, section_loaded_offset

class UsaPeSectionOffsetTests(unittest.TestCase):
    def test_file_offset_uses_pointer_to_raw_data(self):
        sections={".text":{"rva":0x1B2000,"virtual_size":0xBAF523,
                           "raw_size":0xBAF600,"raw_ptr":0x1A6600}}
        offset,name=section_file_offset(sections,0x82000000,0x824CC9B8)
        self.assertEqual(name,".text")
        self.assertEqual(offset,0x4C0FB8)
        self.assertNotEqual(offset,0x824CC9B8-0x82000000)

    def test_loaded_xex_offset_is_va_minus_image_base(self):
        sections={".text":{"rva":0x1B2000,"virtual_size":0xBAF523,
                           "raw_size":0xBAF600,"raw_ptr":0x1A6600}}
        offset,name=section_loaded_offset(sections,0x82000000,0x824CC9B8,4)
        self.assertEqual(name,".text")
        self.assertEqual(offset,0x4CC9B8)
        self.assertNotEqual(offset,section_file_offset(sections,0x82000000,0x824CC9B8)[0])

    def test_disk_file_coordinate_is_not_xex_loaded_coordinate(self):
        sections={".text":{"rva":0x1B2000,"virtual_size":0xBAF523,"raw_size":0xBAF600,"raw_ptr":0x1A6600}}
        file_off,_=section_file_offset(sections,0x82000000,0x824CC9B8)
        loaded_off,_=section_loaded_offset(sections,0x82000000,0x824CC9B8,4)
        self.assertEqual(file_off,0x4C0FB8)
        self.assertEqual(loaded_off,0x4CC9B8)
        self.assertNotEqual(file_off,loaded_off)

    def test_virtual_zero_fill_exists_only_in_loaded_image_coordinate_space(self):
        sections={".text":{"rva":0x1000,"virtual_size":0x2000,
                           "raw_size":0x1000,"raw_ptr":0x400}}
        with self.assertRaisesRegex(ValueError,"not file-backed"):
            section_file_offset(sections,0x82000000,0x82002000)
        self.assertEqual(
            section_loaded_offset(sections,0x82000000,0x82002000,4),
            (0x2000,".text"),
        )

    def test_known_false_call_sites_are_not_bl(self):
        self.assertIsNone(ppc_bl_target(0x81230010,0x824ED2F8))
        self.assertIsNone(ppc_bl_target(0x38E100C0,0x824F4E34))

    def test_relative_bl_displacement(self):
        self.assertEqual(ppc_bl_target(0x48000009,0x1000),0x1008)

if __name__=="__main__":
    unittest.main(verbosity=2)
