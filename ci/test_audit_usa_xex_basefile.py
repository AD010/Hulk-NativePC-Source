#!/usr/bin/env python3
from __future__ import annotations
import hashlib
import struct
import unittest

from audit_usa_xex_basefile import (
    BASEFILE_SIZE,
    FINISH_JOB_CALLBACK,
    FINISH_JOB_TABLE,
    FINISH_JOB_TARGETS,
    IMAGE_BASE,
    JOB_POP_CALLBACK,
    JOB_POP_TABLE,
    JOB_POP_TARGETS,
    QUEUE_CALLBACK_INSTRUCTIONS,
    dispatch_table,
    ppc_i_branch_target,
    guest_offset,
    decode_import_source_word,
    pdata_owner,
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

    def test_jobpop_and_finish_callback_tables_are_pinned_to_usa_guest_addresses(self):
        self.assertEqual(JOB_POP_CALLBACK, 0x8253D868)
        self.assertEqual(JOB_POP_TABLE, 0x8253D8D8)
        self.assertEqual(len(JOB_POP_TARGETS), 15)
        self.assertEqual(len(set(JOB_POP_TARGETS)), 12)
        self.assertEqual(FINISH_JOB_CALLBACK, 0x8253DF88)
        self.assertEqual(FINISH_JOB_TABLE, 0x8253DFDC)
        self.assertEqual(len(FINISH_JOB_TARGETS), 13)
        self.assertEqual(len(set(FINISH_JOB_TARGETS)), 12)
        self.assertEqual(QUEUE_CALLBACK_INSTRUCTIONS[0x82531168], 0x387F0180)
        self.assertEqual(QUEUE_CALLBACK_INSTRUCTIONS[0x825312E4], 0x915F01C4)
        self.assertEqual(QUEUE_CALLBACK_INSTRUCTIONS[0x825312E8], 0x917F01C8)
        self.assertEqual(QUEUE_CALLBACK_INSTRUCTIONS[0x828E7A28], 0x817D0044)
        self.assertEqual(QUEUE_CALLBACK_INSTRUCTIONS[0x828E7860], 0x817D0048)
        self.assertEqual(len(QUEUE_CALLBACK_INSTRUCTIONS), 24)

    def test_dispatch_table_verifier_reads_guest_va_and_joins_targets_to_pdata(self):
        base = 0x1000
        table_va = base + 0x100
        targets = (base + 0x200, base + 0x240)
        image = bytearray(0x400)
        struct.pack_into(">II", image, 0x100, *targets)
        digest = hashlib.sha256(image[0x100:0x108]).hexdigest()
        pdata = [(targets[0], targets[0] + 0x20), (targets[1], targets[1] + 0x20)]
        result = dispatch_table(
            bytes(image), base, pdata, table_va, targets, digest, "fixture JobPop table"
        )
        self.assertEqual(result["basefile_offset"], "0x100")
        self.assertEqual(result["entry_count"], 2)
        self.assertEqual(result["unique_targets"], 2)
        self.assertEqual(result["entries"][0]["target"], "0x00001200")
        self.assertEqual(result["entries"][0]["pdata_owner"], ["0x00001200", "0x00001220"])
        with self.assertRaisesRegex(ValueError, "entries differ"):
            dispatch_table(
                bytes(image), base, pdata, table_va, tuple(reversed(targets)),
                digest, "mutated JobPop table"
            )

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
