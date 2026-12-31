from __future__ import annotations

import struct
import unittest

from hulk_pe_file_image import PEFileImage, PEFormatError


BASE = 0x82000000


def make_pe_file_image(
    *,
    image_size: int = 0x3000,
    text_rva: int = 0x1000,
    text_raw_pointer: int = 0x400,
    text_raw_size: int = 0x1000,
    text_virtual_size: int = 0x1000,
) -> bytearray:
    data = bytearray(text_raw_pointer + text_raw_size)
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
    struct.pack_into("<I", data, optional + 56, image_size)
    struct.pack_into("<I", data, optional + 60, 0x400)
    section = optional + 0xE0
    data[section:section + 8] = b".text\0\0\0"
    struct.pack_into(
        "<IIII", data, section + 8,
        text_virtual_size, text_rva, text_raw_size, text_raw_pointer
    )
    data[text_raw_pointer:text_raw_pointer + text_raw_size] = bytes(
        (index * 17 + 3) & 0xFF for index in range(text_raw_size)
    )
    return data


class PEFileImageTests(unittest.TestCase):
    def test_disk_pe_raw_offset_and_loaded_xex_rva_are_distinct(self):
        raw_data = make_pe_file_image()
        raw_data[0x520:0x528] = b"RAWOFFST"
        raw_data[0x1120:0x1128] = b"RVA-WRNG"
        raw = bytes(raw_data)
        pe = PEFileImage.parse(raw, expected_base=BASE, expected_machine=0x01F2)
        va = BASE + 0x1120
        self.assertEqual(pe.file_offset(va, 8), 0x520)
        self.assertEqual(pe.read_va(va, 8), b"RAWOFFST")
        self.assertEqual(pe.loaded_offset(va, 8), 0x1120)
        self.assertEqual(pe.read_loaded_va(va, 8), b"RVA-WRNG")
        self.assertNotEqual(pe.read_va(va, 8), pe.read_loaded_va(va, 8))

    def test_reconstruction_places_section_at_rva(self):
        raw = bytes(make_pe_file_image())
        pe = PEFileImage.parse(raw, expected_base=BASE)
        loaded = pe.reconstruct_loaded_image()
        self.assertEqual(len(loaded), pe.size_of_image)
        self.assertEqual(loaded[0x1000:0x2000], raw[0x400:0x1400])
        self.assertEqual(loaded[:0x400], raw[:0x400])

    def test_rejects_virtual_tail_that_is_not_file_backed(self):
        raw = bytes(make_pe_file_image(text_virtual_size=0x1800, text_raw_size=0x1000))
        pe = PEFileImage.parse(raw, expected_base=BASE)
        self.assertEqual(len(pe.read_va(BASE + 0x1FFF, 1)), 1)
        with self.assertRaisesRegex(PEFormatError, "not file-backed"):
            pe.read_va(BASE + 0x2000, 1)

    def test_raw_alignment_padding_beyond_virtual_size_is_not_loaded(self):
        raw_data = make_pe_file_image(
            image_size=0x3000, text_virtual_size=0x800, text_raw_size=0x1000
        )
        raw_data[0xC00:0x1400] = b"PAD!" * 0x200
        raw = bytes(raw_data)
        pe = PEFileImage.parse(raw, expected_base=BASE)
        self.assertEqual(pe.file_offset(BASE + 0x17FF, 1), 0xBFF)
        with self.assertRaisesRegex(PEFormatError, "outside one unambiguous section"):
            pe.read_va(BASE + 0x1800, 1)
        loaded = pe.reconstruct_loaded_image()
        self.assertEqual(loaded[0x1000:0x1800], raw[0x400:0xC00])
        self.assertEqual(loaded[0x1800:0x2000], bytes(0x800))

    def test_rejects_file_range_outside_backing(self):
        raw = bytes(make_pe_file_image(text_virtual_size=0x1800, text_raw_size=0x1000))
        pe = PEFileImage.parse(raw, expected_base=BASE)
        with self.assertRaises(PEFormatError):
            pe.read_va(BASE + 0x1FF0, 0x20)

    def test_rejects_wrong_machine_and_overlapping_section_ranges(self):
        raw = bytes(make_pe_file_image())
        with self.assertRaisesRegex(PEFormatError, "machine mismatch"):
            PEFileImage.parse(raw, expected_machine=0x01C0)

        overlapping = bytearray(raw)
        overlapping.extend(bytes(0x100))
        nt = 0x80
        optional = nt + 24
        second = optional + 0xE0 + 40
        struct.pack_into("<H", overlapping, nt + 4 + 2, 2)
        struct.pack_into("<H", overlapping, nt + 4 + 16, 0xE0)
        overlapping[second:second + 8] = b".data\0\0\0"
        struct.pack_into("<IIII", overlapping, second + 8, 0x100, 0x1800, 0x100, 0x1400)
        with self.assertRaisesRegex(PEFormatError, "Overlapping PE virtual sections"):
            PEFileImage.parse(bytes(overlapping), expected_base=BASE)


if __name__ == "__main__":
    unittest.main(verbosity=2)
