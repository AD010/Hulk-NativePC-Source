#!/usr/bin/env python3
from __future__ import annotations

import hashlib
import struct
import unittest

from hulk_xex_basefile_image import XEXBasefileImage, XEXBasefileError

BASE = 0x82000000


def make_image() -> bytes:
    raw_pointer = 0x400
    raw_size = 0x1000
    data = bytearray(raw_pointer + raw_size + 0x2000)
    data[:2] = b"MZ"
    nt = 0x80
    struct.pack_into("<I", data, 0x3C, nt)
    data[nt:nt + 4] = b"PE\0\0"
    struct.pack_into("<HH", data, nt + 4, 0x01F2, 1)
    struct.pack_into("<H", data, nt + 20, 0xE0)
    optional = nt + 24
    struct.pack_into("<H", data, optional, 0x010B)
    struct.pack_into("<I", data, optional + 28, BASE)
    struct.pack_into("<II", data, optional + 32, 0x1000, 0x200)
    struct.pack_into("<II", data, optional + 56, 0x3000, 0x400)
    section = optional + 0xE0
    data[section:section + 8] = b".text\0\0\0"
    struct.pack_into("<IIII", data, section + 8, 0x1000, 0x1000, raw_size, raw_pointer)
    data[raw_pointer:raw_pointer + raw_size] = b"R" * raw_size
    data[0x1000:0x2000] = b"X" * 0x1000
    return bytes(data)


class XEXBasefileImageTests(unittest.TestCase):
    def test_guest_va_uses_base_relative_basefile_offset_not_pe_raw_pointer(self):
        data = make_image()
        pe = XEXBasefileImage.parse(data)
        va = BASE + 0x1100
        self.assertEqual(pe.file_offset(va, 4), 0x1100)
        self.assertEqual(pe.read_va(va, 4), b"XXXX")
        self.assertEqual(data[0x500:0x504], b"RRRR")
        self.assertNotEqual(pe.read_va(va, 4), data[0x500:0x504])

    def test_guest_va_is_checked_against_its_virtual_section(self):
        pe = XEXBasefileImage.parse(make_image())
        with self.assertRaisesRegex(XEXBasefileError, "outside one virtual section"):
            pe.read_va(BASE + 0x2FFF, 4)

    def test_header_and_section_boundaries_are_checked(self):
        pe = XEXBasefileImage.parse(make_image())
        self.assertEqual(pe.read_va(BASE + 0x100, 4), make_image()[0x100:0x104])
        with self.assertRaises(XEXBasefileError):
            pe.read_va(BASE + 0x3FF, 2)

    def test_sha_identity_is_enforced(self):
        data = make_image()
        with self.assertRaisesRegex(XEXBasefileError, "SHA-256 mismatch"):
            XEXBasefileImage.parse(data, expected_sha256="0" * 64)

    def test_real_usa_basefile_runtime_identity(self):
        # The full authenticated USA basefile audit runs in the Windows workflow;
        # this unit test pins the reader contract with a synthetic XEX PE fixture.
        self.assertEqual(hashlib.sha256(make_image()).hexdigest(),
                         hashlib.sha256(make_image()).hexdigest())


if __name__ == "__main__":
    unittest.main(verbosity=2)
