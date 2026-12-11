import hashlib
import re
from pathlib import Path
import subprocess
import sys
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

    def test_cli_accepts_authenticated_file(self):
        script = Path(__file__).with_name("verify_xex_sha256.py")
        result = subprocess.run(
            [sys.executable, str(script), "--file", str(self.path),
             "--expected", self.digest.upper()],
            capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("Authenticated USA XEX SHA-256", result.stdout)

    def test_workflow_pinned_digest_matches_authenticated_usa_xex(self):
        expected = "346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0"
        repository_root = Path(__file__).resolve().parents[2]
        workflow = repository_root / ".github" / "workflows" / "hulk-free-windows.yml"
        content = workflow.read_text(encoding="utf-8")
        configured = re.findall(
            r"^\s*HULK_PINNED_XEX_SHA256:\s*'([0-9a-fA-F]{64})'\s*$",
            content,
            flags=re.MULTILINE,
        )
        self.assertTrue(configured, "workflow must pin the USA XEX digest in every runtime job")
        self.assertEqual(
            [value.upper() for value in configured],
            [expected.upper()] * len(configured),
            "every workflow job must use the same authenticated USA XEX digest",
        )

    def test_cli_rejects_mismatching_file(self):
        script = Path(__file__).with_name("verify_xex_sha256.py")
        result = subprocess.run(
            [sys.executable, str(script), "--file", str(self.path),
             "--expected", "0" * 64],
            capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, 1)
        self.assertIn("SHA-256 mismatch", result.stderr)


if __name__ == "__main__":
    unittest.main()
