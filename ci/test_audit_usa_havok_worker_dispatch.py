import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from audit_usa_havok_worker_dispatch import (
    AuditError, IMAGE_BASE, STUBS, TASKS, decode_relative_bl, va_slice,
)


class PpcRelativeBranchTests(unittest.TestCase):
    def test_decodes_forward_relative_bl(self):
        site = 0x82530A94
        target = 0x8253CC98
        displacement = target - site
        instruction = 0x48000001 | (displacement & 0x03FFFFFC)
        self.assertEqual(decode_relative_bl(site, instruction), target)

    def test_decodes_negative_relative_bl(self):
        site = 0x82540000
        instruction = 0x4BFFFFFD  # relative BL with displacement -4
        self.assertEqual(decode_relative_bl(site, instruction), site - 4)

    def test_rejects_non_branch_instruction(self):
        with self.assertRaisesRegex(AuditError, "not a relative PPC BL"):
            decode_relative_bl(0x82530A94, 0x60000000)

    def test_rejects_absolute_branch(self):
        with self.assertRaisesRegex(AuditError, "not a relative PPC BL"):
            decode_relative_bl(0x82530A94, 0x48000003)


class AddressAndDispatchTableTests(unittest.TestCase):
    def test_va_slice_rejects_below_base_and_overrun(self):
        data = bytes(32)
        with self.assertRaisesRegex(AuditError, "outside mapped image"):
            va_slice(data, IMAGE_BASE - 4, 4)
        with self.assertRaisesRegex(AuditError, "outside mapped image"):
            va_slice(data, IMAGE_BASE + 31, 2)

    def test_dispatch_table_has_15_slots_and_one_no_executor_case(self):
        self.assertEqual(len(STUBS), 15)
        subtypes = [row[0] for row in TASKS]
        self.assertEqual(subtypes, [0, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14])
        self.assertNotIn(2, subtypes)
        self.assertEqual(len(set(subtypes)), len(subtypes))
        self.assertEqual(STUBS[2], 0x82530BD8)


if __name__ == "__main__":
    unittest.main(verbosity=2)
