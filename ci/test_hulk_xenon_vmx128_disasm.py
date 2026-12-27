#!/usr/bin/env python3
"""Unit tests for the source-only Xenon VMX128 disassembler."""
from __future__ import annotations
import struct
import unittest
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import hulk_xenon_vmx128_disasm as decoder


class XenonVmx128Tests(unittest.TestCase):
    def test_vx128_1_store_register_extension(self) -> None:
        text = decoder.decode_vmx128(0x13A161CF)
        self.assertIn("stvx128", text)
        self.assertIn("vr125, r1, r12", text)

    def test_vx128_three_register_floating_point(self) -> None:
        text = decoder.decode_vmx128(0x14006890)
        self.assertIn("vmulfp128", text)
        self.assertIn("vr0, vr0, vr13", text)

    def test_vx128_register_extension_above_31(self) -> None:
        text = decoder.decode_vmx128(0x17DEF73F)
        self.assertIn("vxor128", text)
        self.assertIn("vr126, vr126, vr126", text)

    def test_vx128_permutation_immediate_uses_split_fields(self) -> None:
        # PERMl occupies IBM bits 11..15; PERMh occupies bits 23..25.
        word = 0x18000210 | (0x15 << 16) | (0x5 << 6)
        text = decoder.decode_vmx128(word)
        self.assertIn("vpermwi128", text)
        self.assertIn("0x0b5", text)

    def test_classic_altivec_lvlx_not_supported_by_capstone(self) -> None:
        text = decoder.decode_vmx128(0x7DA05C0E)
        self.assertIn("lvlx", text)
        self.assertIn("v13, r0, r11", text)

    @unittest.skipIf(decoder.Cs is None, "Capstone is an optional offline toolchain dependency")
    def test_mapped_image_address_translation_and_normal_ppc(self) -> None:
        # mflr r12; then one known VMX128 stvx instruction.
        data = struct.pack(">II", 0x7D8802A6, 0x13A161CF)
        rows = decoder.disassemble(data, decoder.BASE, decoder.BASE + len(data))
        self.assertIn("mflr", rows[0])
        self.assertIn("stvx128", rows[1])
        self.assertTrue(rows[0].startswith("82000000"))
        self.assertTrue(rows[1].startswith("82000004"))

    def test_unaligned_and_out_of_image_ranges_fail_closed(self) -> None:
        with self.assertRaises(ValueError):
            decoder.disassemble(b"\0" * 8, decoder.BASE + 1, decoder.BASE + 8)
        with self.assertRaises(ValueError):
            decoder.disassemble(b"\0" * 8, decoder.BASE, decoder.BASE + 12)


if __name__ == "__main__":
    unittest.main(verbosity=2)
