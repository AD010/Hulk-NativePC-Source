import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from audit_usa_havok_worker_dispatch import (
    AuditError, IMAGE_BASE, RETRACTED_EVIDENCE_STATUS, decode_relative_bl, va_slice,
)
from hulk_pe_file_image import PEFileImage, PEFormatError


def make_file_image() -> bytearray:
    image = bytearray(0x1400)
    image[:2] = b"MZ"
    nt = 0x80
    struct.pack_into("<I", image, 0x3C, nt)
    image[nt:nt + 4] = b"PE\0\0"
    struct.pack_into("<HH", image, nt + 4, 0x01F2, 1)
    struct.pack_into("<H", image, nt + 20, 0xE0)
    optional = nt + 24
    struct.pack_into("<H", image, optional, 0x010B)
    struct.pack_into("<I", image, optional + 28, IMAGE_BASE)
    struct.pack_into("<II", image, optional + 32, 0x1000, 0x200)
    struct.pack_into("<I", image, optional + 56, 0x2000)
    struct.pack_into("<I", image, optional + 60, 0x400)
    section = optional + 0xE0
    image[section:section + 8] = b".text\0\0\0"
    struct.pack_into("<IIII", image, section + 8, 0x1000, 0x1000, 0x1000, 0x400)
    image[0x400:0x404] = bytes([0x60, 0, 0, 0])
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
            va_slice(pe, IMAGE_BASE + 0x1FFF, 2)
        with self.assertRaises(PEFormatError):
            pe.read_va(IMAGE_BASE + 0x1800, 0x900)

    def test_old_dispatch_assertions_are_explicitly_retracted(self):
        self.assertEqual(
            RETRACTED_EVIDENCE_STATUS, "RETRACTED_BY_CP377_CP378"
        )


if __name__ == "__main__":
    unittest.main(verbosity=2)
