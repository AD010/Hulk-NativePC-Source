#!/usr/bin/env python3
from __future__ import annotations
import unittest

from audit_usa_xex_basefile import (
    ppc_i_branch_target, guest_offset, decode_import_source_word, pdata_owner, BASEFILE_SIZE, IMAGE_BASE
)

class UsaXexBasefileAuditTests(unittest.TestCase):
    def test_import_descriptor_keeps_middle_byte_and_matches_cpp_decoder(self):
        self.assertEqual(decode_import_source_word(0x000100D1), (0, 0x00D1))
        self.assertEqual(decode_import_source_word(0x01000135), (1, 0x0135))
        with self.assertRaisesRegex(ValueError, "invalid XEX import descriptor type"):
            decode_import_source_word(0x02000135)

    def test_guest_va_maps_to_basefile_offset_not_pe_raw_pointer(self):
        self.assertEqual(guest_offset(0x82530990, IMAGE_BASE, 4, BASEFILE_SIZE), 0x530990)
        # The old PE raw-pointer map for .text is displaced by 0xBA00.
        self.assertNotEqual(0x530990, 0x1A6600 + (0x82530990 - 0x821B2000))

    def test_embedded_dispatch_table_maps_to_its_enclosing_pdata_function(self):
        pdata = [(0x82530990, 0x82530C30)]
        self.assertEqual(pdata_owner(pdata, 0x82530990), (0x82530990, 0x82530C30))
        self.assertEqual(pdata_owner(pdata, 0x82530A4C), (0x82530990, 0x82530C30))
        self.assertIsNone(pdata_owner(pdata, 0x82530C30))

    def test_ppc_i_form_branch_decodes_link_and_relative_target(self):
        self.assertEqual(ppc_i_branch_target(0x82530CD8, 0x48000009),
                         (0x82530CE0, True, False))
        self.assertIsNone(ppc_i_branch_target(0x82530CD8, 0x60000000))

    def test_guest_va_rejects_wrap_and_out_of_range(self):
        with self.assertRaises(ValueError):
            guest_offset(IMAGE_BASE - 4, IMAGE_BASE, 4, BASEFILE_SIZE)
        with self.assertRaises(ValueError):
            guest_offset(IMAGE_BASE + BASEFILE_SIZE - 2, IMAGE_BASE, 4, BASEFILE_SIZE)

if __name__ == "__main__":
    unittest.main(verbosity=2)
