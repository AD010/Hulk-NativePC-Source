from __future__ import annotations

import hashlib
import unittest

from restore_usa_mapped_image import (
    MAPPED_SHA256,
    MAPPED_SIZE,
    XEX_SHA256,
    restore,
)


class RestoreUsaMappedImageTests(unittest.TestCase):
    def test_source_and_output_identities_are_pinned(self):
        self.assertEqual(
            XEX_SHA256,
            "346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0",
        )
        self.assertEqual(
            MAPPED_SHA256,
            "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29",
        )
        self.assertEqual(MAPPED_SIZE, 21_594_112)

    def test_wrong_xex_is_rejected_before_header_parsing(self):
        with self.assertRaisesRegex(ValueError, "unexpected USA XEX SHA-256"):
            restore(b"not the pinned XEX")

    def test_digest_constants_are_well_formed(self):
        self.assertEqual(len(bytes.fromhex(XEX_SHA256)), 32)
        self.assertEqual(len(bytes.fromhex(MAPPED_SHA256)), 32)


if __name__ == "__main__":
    unittest.main(verbosity=2)
