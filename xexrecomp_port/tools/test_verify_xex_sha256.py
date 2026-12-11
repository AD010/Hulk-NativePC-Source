import hashlib
from pathlib import Path
import tempfile
import unittest

from verify_xex_sha256 import verify_xex


class VerifyXexSha256Tests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name) / "default.xex"
        self.payload = b"authenticated USA XEX test bytes"
        self.path.write_bytes(self.payload)
        self.digest = hashlib.sha256(self.payload).hexdigest()

    def test_matching_digest_accepts_uppercase_and_outer_whitespace(self):
        self.assertEqual(verify_xex(self.path, f"  {self.digest.upper()}\n"), self.digest)

    def test_mismatching_digest_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "SHA-256 mismatch"):
            verify_xex(self.path, "0" * 64)

    def test_malformed_digest_is_rejected_before_reading_file(self):
        with self.assertRaisesRegex(ValueError, "64 hexadecimal"):
            verify_xex(self.path, "not-a-digest")

    def test_missing_input_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "missing"):
            verify_xex(self.path.with_name("missing.xex"), self.digest)

    def test_directory_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "regular file"):
            verify_xex(Path(self.temp.name), self.digest)


if __name__ == "__main__":
    unittest.main()
