from __future__ import annotations

import hashlib
import struct
import unittest

from generate_usa_native_class_catalog import XexBasefile, bl


BASE = 0x82000000


def make_basefile() -> bytes:
    data = bytearray(0x4000)
    data[:2] = b"MZ"
    nt = 0x80
    struct.pack_into("<I", data, 0x3C, nt)
    data[nt:nt + 4] = b"PE\0\0"
    struct.pack_into("<HH", data, nt + 4, 0x01F2, 3)
    struct.pack_into("<H", data, nt + 20, 0xE0)
    optional = nt + 24
    struct.pack_into("<H", data, optional, 0x010B)
    struct.pack_into("<I", data, optional + 28, BASE)
    struct.pack_into("<II", data, optional + 32, 0x1000, 0x200)
    struct.pack_into("<II", data, optional + 56, 0x4000, 0x400)

    section = optional + 0xE0
    for name, virtual_size, rva, raw_size, raw_pointer in (
        (b".text", 0x1000, 0x1000, 0x1000, 0x400),
        (b".rdata", 0x1000, 0x2000, 0x1000, 0x1400),
        (b".data", 0x1000, 0x3000, 0x1000, 0x2400),
    ):
        data[section:section + len(name)] = name
        struct.pack_into(
            "<IIII", data, section + 8,
            virtual_size, rva, raw_size, raw_pointer,
        )
        section += 40

    # Conventional PE raw-pointer locations deliberately contain decoy bytes.
    data[0x400:0x1400] = b"R" * 0x1000
    data[0x1400:0x2400] = b"S" * 0x1000
    data[0x2400:0x3400] = b"T" * 0x1000

    # Real XEX guest bytes live at their RVA offsets.
    data[0x1010:0x1014] = bytes.fromhex("48000009")
    data[0x2000:0x2005] = b"Class"
    data[0x2005] = 0
    return bytes(data)


class UsaNativeClassCatalogTests(unittest.TestCase):
    def test_guest_code_and_strings_use_rva_offsets_not_pe_raw_pointers(self):
        data = make_basefile()
        image = XexBasefile(data, expected_sha256=hashlib.sha256(data).hexdigest(),
                            enforce_usa_geometry=False)
        self.assertEqual(image.read(BASE + 0x1010, 4, ".text"), bytes.fromhex("48000009"))
        self.assertEqual(image.read(BASE + 0x2000, 6, ".rdata"), b"Class\0")
        self.assertNotEqual(data[0x400 + 0x10:0x400 + 0x14], bytes.fromhex("48000009"))
        self.assertEqual(image.image.basefile_offset(BASE + 0x1010, 4), 0x1010)

    def test_virtual_zero_fill_metadata_addresses_remain_valid(self):
        data = make_basefile()
        image = XexBasefile(data, expected_sha256=hashlib.sha256(data).hexdigest(),
                            enforce_usa_geometry=False)
        self.assertEqual(image.virtual_range(BASE + 0x3FF0, 4, ".data").name, ".data")
        with self.assertRaises(ValueError):
            image.virtual_range(BASE + 0x4000, 4, ".data")

    def test_bl_words(self):
        self.assertEqual(bl(0x48000009, 0x1000), 0x1008)
        self.assertIsNone(bl(0x81230010, 0x824ED2F8))
        self.assertIsNone(bl(0x38E100C0, 0x824F4E34))


if __name__ == "__main__":
    unittest.main(verbosity=2)
