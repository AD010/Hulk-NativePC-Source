from __future__ import annotations

import hashlib
import tempfile
import unittest
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from unittest.mock import patch

from restore_usa_mapped_image import (
    BASEFILE_SHA256,
    BASEFILE_SIZE,
    MAPPED_SHA256,
    MAPPED_SIZE,
    XEX_SHA256,
    main,
    restore,
)


class RestoreUsaMappedImageTests(unittest.TestCase):
    def test_source_and_output_identities_are_pinned(self):
        self.assertEqual(
            XEX_SHA256,
            "346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0",
        )
        self.assertEqual(
            BASEFILE_SHA256,
            "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29",
        )
        self.assertEqual(BASEFILE_SIZE, 21_594_112)
        self.assertEqual(MAPPED_SHA256, BASEFILE_SHA256)
        self.assertEqual(MAPPED_SIZE, BASEFILE_SIZE)

    def test_wrong_xex_is_rejected_before_header_parsing(self):
        with self.assertRaisesRegex(ValueError, "unexpected USA XEX SHA-256"):
            restore(b"not the pinned XEX")

    def test_cli_writes_and_reports_the_restored_basefile(self):
        restored = b"MZ" + bytes(range(1, 63))
        with tempfile.TemporaryDirectory() as directory:
            source = Path(directory) / "input.xex"
            output = Path(directory) / "restored-basefile.bin"
            source.write_bytes(b"authenticated input fixture")
            stdout = StringIO()
            with patch("restore_usa_mapped_image.restore", return_value=restored):
                with redirect_stdout(stdout):
                    result = main([str(source), str(output)])
            self.assertEqual(result, 0)
            self.assertEqual(output.read_bytes(), restored)
            text = stdout.getvalue()
            digest = hashlib.sha256(restored).hexdigest()
            self.assertIn(f"restored_xex_basefile_size={len(restored)}", text)
            self.assertIn(f"restored_xex_basefile_sha256={digest}", text)
            self.assertIn(f"mapped_size={len(restored)}", text)
            self.assertIn(f"mapped_sha256={digest}", text)

    def test_digest_constants_are_well_formed(self):
        self.assertEqual(len(bytes.fromhex(XEX_SHA256)), 32)
        self.assertEqual(len(bytes.fromhex(MAPPED_SHA256)), 32)


if __name__ == "__main__":
    unittest.main(verbosity=2)
