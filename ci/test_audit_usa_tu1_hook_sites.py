#!/usr/bin/env python3
import struct
import unittest

from audit_usa_tu1_hook_sites import (
    AuditError,
    _decode_one,
    normalize_instruction,
    parse_pdata_bytes,
    pdata_owner,
    format_hook_summary,
)


class Tu1HookAuditTests(unittest.TestCase):
    def test_normalizes_hex_memory_displacements_and_register_spacing(self):
        self.assertEqual(
            normalize_instruction("stfs f11, 0xd8(r31)"),
            normalize_instruction("stfs f11,216(r31)"),
        )
        self.assertNotEqual(
            normalize_instruction("stfs f11,216(r31)"),
            normalize_instruction("stfs f10,216(r31)"),
        )

    def test_relative_branch_destinations_remain_guest_virtual_addresses(self):
        self.assertEqual(
            normalize_instruction("bl 0x826C9208"),
            normalize_instruction("bl 0x826C9208"),
        )
        self.assertEqual(
            normalize_instruction("b 0x82299F90"),
            normalize_instruction("b 0x82299F90"),
        )


    def test_original_hook_and_resume_vas_are_strict_execution_sites(self):
        from audit_usa_tu1_hook_sites import required_hook_pcs

        required = required_hook_pcs()
        self.assertNotIn(0x822991A0, required)
        self.assertNotIn(0x822991A4, required)
        self.assertIn(0x822991A8, required)
        self.assertIn(0x822991AC, required)
        self.assertIn(0x82299DC0, required)
        self.assertIn(0x82293FBC, required)

    def test_parses_and_owns_pdata_functions(self):
        first = struct.pack(">II", 0x82299160, (0x40 << 8) | 8)
        second = struct.pack(">II", 0x82299A00, (0x80 << 8) | 12)
        rows = parse_pdata_bytes(first + second)
        self.assertEqual(len(rows), 2)
        self.assertEqual(pdata_owner(rows, 0x822991A8)["start"], 0x82299160)
        self.assertEqual(pdata_owner(rows, 0x82299A00)["start"], 0x82299A00)
        self.assertIsNone(pdata_owner(rows, 0x82299300))

    def test_rejects_overlapping_or_malformed_intervals(self):
        overlap = (
            struct.pack(">II", 0x82299160, (0x80 << 8) | 8)
            + struct.pack(">II", 0x82299300, (0x20 << 8) | 4)
        )
        with self.assertRaisesRegex(AuditError, "Overlapping"):
            parse_pdata_bytes(overlap)
        with self.assertRaisesRegex(AuditError, "non-empty"):
            parse_pdata_bytes(b"")

    def test_decode_failure_reports_section_correct_file_offset_and_raw_word(self):
        class FakePe:
            def file_offset(self, address, size):
                self.asserted = (address, size)
                return 0x1A6600 + (address - 0x82000000 - 0x1B2000)

            def read_va(self, address, size):
                return bytes.fromhex("FFFFFFFF")

        class EmptyDecoder:
            def disasm(self, raw, address, count=1):
                return iter(())

        with self.assertRaisesRegex(
            AuditError, r"0x822991A0: pe_file_offset=0x28D7A0 raw=FFFFFFFF"
        ):
            _decode_one(EmptyDecoder(), FakePe(), 0x822991A0)

    def test_hook_summary_uses_the_guest_pc_field_from_json_report(self):
        hook = {
            "name": "HulkTUWaterOrigin",
            "pc": "0x822991A8",
            "pdata_owner": "0x82299160",
        }
        self.assertEqual(
            format_hook_summary(hook),
            "[HULK/TU1-HOOK] HulkTUWaterOrigin PC=0x822991A8 owner=0x82299160",
        )

    def test_zero_terminator_must_be_final(self):
        raw = (
            struct.pack(">II", 0x82299160, (0x20 << 8) | 4)
            + b"\0" * 8
            + struct.pack(">II", 0x82299A00, (0x20 << 8) | 4)
        )
        with self.assertRaisesRegex(AuditError, "after terminator"):
            parse_pdata_bytes(raw)


if __name__ == "__main__":
    unittest.main(verbosity=2)
