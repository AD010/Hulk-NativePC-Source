#!/usr/bin/env python3
import struct
import unittest

from audit_usa_tu1_hook_sites import (
    AuditError,
    _decode_one,
    normalize_instruction,
    parse_pdata_bytes,
    pdata_owner,
    relocate_expected_instruction,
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

    def test_relative_branch_destinations_follow_corrected_guest_pc_delta(self):
        self.assertEqual(
            relocate_expected_instruction("bl 0x826bd808", 0xBA00),
            "bl 0x826C9208",
        )
        self.assertEqual(
            relocate_expected_instruction("b 0x8228e590", 0xBA00),
            "b 0x82299F90",
        )
        self.assertEqual(
            relocate_expected_instruction("stfs f11,220(r31)", 0xBA00),
            "stfs f11,220(r31)",
        )


    def test_only_corrected_hook_and_resume_vas_are_strict_execution_sites(self):
        from audit_usa_tu1_hook_sites import required_hook_pcs

        required = required_hook_pcs(0xBA00)
        self.assertNotIn(0x822991A0, required)
        self.assertNotIn(0x822991A4, required)
        self.assertIn(0x822991A8, required)
        self.assertIn(0x822991AC, required)
        self.assertIn(0x82299DC0, required)
        self.assertIn(0x82293FBC, required)

    def test_parses_and_owns_pdata_functions(self):
        first = struct.pack(">II", 0x82299160, (0x40 << 8) | 8)
        second = struct.pack(">II", 0x82299718, (0x80 << 8) | 12)
        rows = parse_pdata_bytes(first + second)
        self.assertEqual(len(rows), 2)
        self.assertEqual(pdata_owner(rows, 0x822991A8)["start"], 0x82299160)
        self.assertEqual(pdata_owner(rows, 0x82299718)["start"], 0x82299718)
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

    def test_decode_failure_reports_original_file_offset_and_raw_word(self):
        class FakePe:
            def file_offset(self, address, size):
                self.asserted = (address, size)
                return 0x28D7A0

            def read_va(self, address, size):
                return bytes.fromhex("FFFFFFFF")

        class EmptyDecoder:
            def disasm(self, raw, address, count=1):
                return iter(())

        with self.assertRaisesRegex(
            AuditError, r"0x822991A0: file_offset=0x281DA0 raw=FFFFFFFF"
        ):
            _decode_one(EmptyDecoder(), FakePe(), 0x822991A0)

    def test_zero_terminator_must_be_final(self):
        raw = (
            struct.pack(">II", 0x82299160, (0x20 << 8) | 4)
            + b"\0" * 8
            + struct.pack(">II", 0x82299718, (0x20 << 8) | 4)
        )
        with self.assertRaisesRegex(AuditError, "after terminator"):
            parse_pdata_bytes(raw)


if __name__ == "__main__":
    unittest.main(verbosity=2)
