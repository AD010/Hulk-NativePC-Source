import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from audit_usa_havok_worker_dispatch import (
    AuditError, IMAGE_BASE, RETRACTED_EVIDENCE_STATUS, decode_relative_bl,
    parse_embedded_pdata, pdata_owner, render_pdata_owner, va_slice,
)
from hulk_pe_file_image import PEFileImage, PEFormatError


def make_file_image(*, pdata_virtual_size: int = 0x1000, pdata_raw_size: int = 0x1000) -> bytearray:
    raw_pointer_text = 0x400
    raw_pointer_pdata = 0x1400
    if not 0 < pdata_virtual_size <= pdata_raw_size <= 0x1000 or pdata_virtual_size & 7:
        raise ValueError("PData fixture extents must be ordered, bounded and 8-byte aligned")
    image = bytearray(0x2400)
    image[:2] = b"MZ"
    nt = 0x80
    struct.pack_into("<I", image, 0x3C, nt)
    image[nt:nt + 4] = b"PE\0\0"
    struct.pack_into("<HH", image, nt + 4, 0x01F2, 2)
    struct.pack_into("<H", image, nt + 20, 0xE0)
    optional = nt + 24
    struct.pack_into("<H", image, optional, 0x010B)
    struct.pack_into("<I", image, optional + 28, IMAGE_BASE)
    struct.pack_into("<II", image, optional + 32, 0x1000, 0x200)
    struct.pack_into("<I", image, optional + 56, 0x3000)
    struct.pack_into("<I", image, optional + 60, 0x400)
    text_section = optional + 0xE0
    image[text_section:text_section + 8] = b".text\0\0\0"
    struct.pack_into(
        "<IIII", image, text_section + 8, 0x1000, 0x1000, 0x1000, raw_pointer_text
    )
    pdata_section = text_section + 40
    image[pdata_section:pdata_section + 8] = b".pdata\0\0"
    struct.pack_into(
        "<IIII", image, pdata_section + 8,
        pdata_virtual_size, 0x2000, pdata_raw_size, raw_pointer_pdata
    )
    image[raw_pointer_text:raw_pointer_text + 4] = bytes([0x60, 0, 0, 0])
    # Function A: [BASE+0x1010, BASE+0x1080), 28 instructions, 2 prolog words.
    struct.pack_into(">II", image, raw_pointer_pdata, IMAGE_BASE + 0x1010, (28 << 8) | 2)
    # Function B: [BASE+0x1100, BASE+0x1180), 32 instructions, 4 prolog words.
    struct.pack_into(">II", image, raw_pointer_pdata + 8, IMAGE_BASE + 0x1100, (32 << 8) | 4)
    return image


class PpcRelativeBranchTests(unittest.TestCase):
    def test_decodes_forward_relative_bl(self):
        site = 0x82530A94
        target = 0x8253CC98
        displacement = target - site
        instruction = 0x48000001 | (displacement & 0x03FFFFFC)
        self.assertEqual(decode_relative_bl(site, instruction), target)

    def test_decodes_negative_relative_bl(self):
        site = 0x82540000
        instruction = 0x4BFFFFFD
        self.assertEqual(decode_relative_bl(site, instruction), site - 4)

    def test_rejects_non_branch_instruction(self):
        with self.assertRaisesRegex(AuditError, "not a relative PPC BL"):
            decode_relative_bl(0x82530A94, 0x60000000)

    def test_rejects_absolute_branch(self):
        with self.assertRaisesRegex(AuditError, "not a relative PPC BL"):
            decode_relative_bl(0x82530A94, 0x48000003)


class AddressAndRetractionTests(unittest.TestCase):
    def test_va_slice_uses_pointer_to_raw_data_not_va_minus_base(self):
        raw = bytes(make_file_image())
        pe = PEFileImage.parse(
            raw, expected_base=IMAGE_BASE, expected_machine=0x01F2
        )
        self.assertEqual(
            va_slice(pe, IMAGE_BASE + 0x1000, 4),
            bytes([0x60, 0, 0, 0]),
        )
        self.assertNotEqual(raw[0x1000:0x1004], bytes([0x60, 0, 0, 0]))
        loaded = pe.reconstruct_loaded_image()
        self.assertEqual(loaded[0x1000:0x1004], bytes([0x60, 0, 0, 0]))

    def test_va_slice_rejects_unbacked_and_out_of_image_ranges(self):
        pe = PEFileImage.parse(
            bytes(make_file_image()), expected_base=IMAGE_BASE, expected_machine=0x01F2
        )
        with self.assertRaises(AuditError):
            va_slice(pe, IMAGE_BASE - 4, 4)
        with self.assertRaises(AuditError):
            va_slice(pe, IMAGE_BASE + 0x2FFF, 2)
        with self.assertRaises(PEFormatError):
            pe.read_va(IMAGE_BASE + 0x1800, 0x900)

    def test_pdata_parser_reads_the_file_backed_section_and_joins_function_owners(self):
        pe = PEFileImage.parse(
            bytes(make_file_image()), expected_base=IMAGE_BASE, expected_machine=0x01F2
        )
        rows, report = parse_embedded_pdata(pe)
        self.assertEqual(report["rva"], "0x2000")
        self.assertEqual(report["raw_pointer"], "0x1400")
        self.assertEqual(report["virtual_size"], 0x1000)
        self.assertEqual(report["raw_size"], 0x1000)
        self.assertEqual(report["file_backed_size"], 0x1000)
        self.assertEqual(report["raw_alignment_padding_bytes"], 0)
        self.assertEqual(report["function_count"], 2)
        self.assertEqual(
            render_pdata_owner(pdata_owner(rows, IMAGE_BASE + 0x1020)),
            "0x82001010..0x82001080",
        )
        self.assertIsNone(pdata_owner(rows, IMAGE_BASE + 0x1080))
        self.assertEqual(
            render_pdata_owner(pdata_owner(rows, IMAGE_BASE + 0x1160)),
            "0x82001100..0x82001180",
        )

    def test_pdata_rejects_overlapping_function_intervals(self):
        raw = make_file_image()
        struct.pack_into(">II", raw, 0x1400 + 16, IMAGE_BASE + 0x1070, (16 << 8) | 2)
        pe = PEFileImage.parse(bytes(raw), expected_base=IMAGE_BASE, expected_machine=0x01F2)
        with self.assertRaisesRegex(AuditError, "Overlapping"):
            parse_embedded_pdata(pe)

    def test_pdata_parser_excludes_file_padding_beyond_virtual_size(self):
        raw = make_file_image(pdata_virtual_size=0x800, pdata_raw_size=0x1000)
        # Bytes after VirtualSize are present in the PE file but not mapped
        # into the guest image. They must not be parsed as PData records.
        raw[0x1400 + 0x800:0x1400 + 0x1000] = b"PAD!" * 0x200
        pe = PEFileImage.parse(bytes(raw), expected_base=IMAGE_BASE, expected_machine=0x01F2)
        section = pe.section(".pdata")
        self.assertEqual(section.virtual_size, 0x800)
        self.assertEqual(section.raw_size, 0x1000)
        self.assertEqual(section.file_backed_extent, 0x800)
        rows, report = parse_embedded_pdata(pe)
        self.assertEqual(report["function_count"], 2)
        self.assertEqual(report["file_backed_size"], 0x800)
        self.assertEqual(report["raw_alignment_padding_bytes"], 0x800)
        self.assertEqual(len(rows), 2)

    def test_old_dispatch_assertions_are_explicitly_retracted(self):
        self.assertEqual(
            RETRACTED_EVIDENCE_STATUS, "RETRACTED_BY_CP377_CP378"
        )


if __name__ == "__main__":
    unittest.main(verbosity=2)
