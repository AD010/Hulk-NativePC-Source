#!/usr/bin/env python3
"""Synthetic PE-file-image regressions for the USA EndVertices instruction auditor."""
from __future__ import annotations

import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from verify_endvertices_call_sites import (
    EXPECTED_CALLSITES, EXPECTED_IMAGE_BASE, HELPER, HELPER_WORDS,
    PINNED_SHA256, branch_target, verify_image,
)

TEXT_RVA = 0x00600000
TEXT_RAW = 0x00000400
TEXT_SIZE = 0x00300000
PDATA_RVA = 0x00910000
PDATA_RAW = TEXT_RAW + TEXT_SIZE
PDATA_SIZE = 0x00001000
IMAGE_SIZE = 0x0140E200


def put_be32(buffer: bytearray, offset: int, value: int) -> None:
    struct.pack_into(">I", buffer, offset, value)


def pe_file_offset(rva: int) -> int:
    if TEXT_RVA <= rva < TEXT_RVA + TEXT_SIZE:
        return TEXT_RAW + rva - TEXT_RVA
    if PDATA_RVA <= rva < PDATA_RVA + PDATA_SIZE:
        return PDATA_RAW + rva - PDATA_RVA
    raise AssertionError(f"RVA outside synthetic sections: 0x{rva:X}")


def make_pe_file_image() -> bytes:
    data = bytearray(PDATA_RAW + PDATA_SIZE)
    data[0:2] = b"MZ"
    struct.pack_into("<I", data, 0x3C, 0x80)
    data[0x80:0x84] = b"PE\0\0"

    coff = 0x84
    struct.pack_into("<HHIIIHH", data, coff, 0x01F2, 2, 0, 0, 0, 224, 0x0002)
    optional = coff + 20
    struct.pack_into("<H", data, optional, 0x010B)
    struct.pack_into("<I", data, optional + 28, EXPECTED_IMAGE_BASE)
    struct.pack_into("<I", data, optional + 32, 0x1000)
    struct.pack_into("<I", data, optional + 36, 0x200)
    struct.pack_into("<I", data, optional + 56, IMAGE_SIZE)
    struct.pack_into("<I", data, optional + 60, 0x400)
    struct.pack_into("<I", data, optional + 92, 16)
    directories = optional + 96
    struct.pack_into("<II", data, directories + 3 * 8, PDATA_RVA, 16)

    section_table = optional + 224
    data[section_table:section_table + 8] = b".text\0\0\0"
    struct.pack_into("<IIII", data, section_table + 8,
                     TEXT_SIZE, TEXT_RVA, TEXT_SIZE, TEXT_RAW)
    struct.pack_into("<I", data, section_table + 36, 0x60000020)

    pdata = section_table + 40
    data[pdata:pdata + 8] = b".pdata\0\0"
    struct.pack_into("<IIII", data, pdata + 8,
                     PDATA_SIZE, PDATA_RVA, PDATA_SIZE, PDATA_RAW)
    struct.pack_into("<I", data, pdata + 36, 0x40000040)

    helper_rva = HELPER - EXPECTED_IMAGE_BASE
    helper_offset = pe_file_offset(helper_rva)
    for index, word in enumerate(HELPER_WORDS):
        put_be32(data, helper_offset + index * 4, word)

    for call, record in EXPECTED_CALLSITES.items():
        call_rva = call - EXPECTED_IMAGE_BASE
        displacement = HELPER - call
        instruction = 0x48000001 | (displacement & 0x03FFFFFC)
        if branch_target(call, instruction) != HELPER:
            raise AssertionError("synthetic PPC BL target calculation failed")
        put_be32(data, pe_file_offset(call_rva), instruction)
        put_be32(data, pe_file_offset(record["post"] - EXPECTED_IMAGE_BASE),
                 record["post_word"])

    for index, (begin, words) in enumerate(((0x82676328, 16), (0x82676508, 9))):
        put_be32(data, PDATA_RAW + index * 8, begin)
        put_be32(data, PDATA_RAW + index * 8 + 4, words << 8)
    return bytes(data)


class EndVerticesFileImageTests(unittest.TestCase):
    def test_multiple_signature_matches_are_reported_inconclusive(self):
        damaged = bytearray(self.image)
        second = 0x82678000
        second_offset = pe_file_offset(second - EXPECTED_IMAGE_BASE)
        signature = struct.pack(">III", *HELPER_WORDS)
        damaged[second_offset:second_offset + len(signature)] = signature
        report = verify_image(bytes(damaged), expected_sha256=None)
        self.assertEqual(report["status"], "INCONCLUSIVE")
        self.assertEqual(report["candidate_count"], 2)
        self.assertIsNone(report["helper"])
        self.assertEqual(
            sorted(row["va"] for row in report["candidates"]),
            sorted([f"0x{HELPER:08X}", f"0x{second:08X}"]),
        )


    def setUp(self):
        self.image = make_pe_file_image()

    def test_uses_pointer_to_raw_data_not_rva_as_file_offset(self):
        self.assertNotEqual(TEXT_RAW, TEXT_RVA)
        self.assertNotEqual(PDATA_RAW, PDATA_RVA)
        report = verify_image(
            self.image,
            expected_sha256=None,
            expected_callsites=EXPECTED_CALLSITES,
        )
        self.assertEqual(report["status"], "PASS")
        self.assertEqual(report["source_layout"],
                         "decrypted_pe_file_image_pointer_to_raw_data")
        self.assertEqual(report["helper"]["words"],
                         [f"0x{x:08X}" for x in HELPER_WORDS])
        self.assertEqual(len(report["call_sites"]), 2)
        self.assertEqual([row["bl"] for row in report["call_sites"]],
                         ["0x82676340", "0x82676514"])
        self.assertEqual([row["post_instruction"] for row in report["call_sites"]],
                         ["0x39600009", "0x38600000"])

    def test_rejects_wrong_helper_instruction_words(self):
        damaged = bytearray(self.image)
        put_be32(damaged, pe_file_offset(HELPER - EXPECTED_IMAGE_BASE), 0x60000000)
        report = verify_image(bytes(damaged), expected_sha256=None)
        self.assertEqual(report["status"], "UNMAPPED")
        self.assertEqual(report["candidate_count"], 0)

    def test_rejects_missing_direct_bl_to_helper(self):
        damaged = bytearray(self.image)
        put_be32(damaged, pe_file_offset(0x82676340 - EXPECTED_IMAGE_BASE), 0x60000000)
        with self.assertRaisesRegex(ValueError, "direct-BL call-site mismatch"):
            verify_image(bytes(damaged), expected_sha256=None,
                         expected_callsites=EXPECTED_CALLSITES)

    def test_rejects_an_extra_direct_bl_to_helper(self):
        damaged = bytearray(self.image)
        extra_call = 0x82677000
        displacement = HELPER - extra_call
        put_be32(damaged, pe_file_offset(extra_call - EXPECTED_IMAGE_BASE),
                 0x48000001 | (displacement & 0x03FFFFFC))
        with self.assertRaisesRegex(ValueError, "direct-BL call-site mismatch"):
            verify_image(bytes(damaged), expected_sha256=None,
                         expected_callsites=EXPECTED_CALLSITES)

    def test_rejects_wrong_post_call_instruction(self):
        damaged = bytearray(self.image)
        post = EXPECTED_CALLSITES[0x82676340]["post"]
        put_be32(damaged, pe_file_offset(post - EXPECTED_IMAGE_BASE), 0x60000000)
        with self.assertRaisesRegex(ValueError, "post-call instruction mismatch"):
            verify_image(bytes(damaged), expected_sha256=None,
                         expected_callsites=EXPECTED_CALLSITES)

    def test_rejects_wrong_caller_pdata_length(self):
        damaged = bytearray(self.image)
        put_be32(damaged, PDATA_RAW + 4, 15 << 8)
        with self.assertRaisesRegex(ValueError, "caller .pdata mismatch"):
            verify_image(bytes(damaged), expected_sha256=None,
                         expected_callsites=EXPECTED_CALLSITES)

    def test_rejects_unpinned_file_image_in_production_mode(self):
        with self.assertRaisesRegex(ValueError, "SHA-256 mismatch"):
            verify_image(self.image, expected_sha256=PINNED_SHA256)


if __name__ == "__main__":
    unittest.main(verbosity=2)
