#!/usr/bin/env python3
import sys
import unittest
from pathlib import Path

SDK_ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else None
from patch_sdk_ob_open_object_by_name import INSERT, patch_sdk, patch_source

FIXTURE = """// objects and waits

KERNEL_EXPORT(0xCF, NtClose) { return CloseHandle(a[0]) ? kSuccess : kInvalidHandle; }
"""

class ObOpenObjectByNameTests(unittest.TestCase):
    def test_registers_the_exact_ordinal_and_four_argument_abi(self):
        out = patch_source(FIXTURE)
        self.assertEqual(out.count("KERNEL_EXPORT(0x10D, ObOpenObjectByName)"), 1)
        for token in ("if (!a[0] || !a[3])", "R32(a[0] + 4u)",
                      "ReadAnsiString(name_address)", "FindNamed(name)",
                      "W32(a[3], NewHandle(object))", "return kObjectNameNotFound;"):
            self.assertIn(token, out)

    def test_object_type_and_parse_context_remain_unused_as_in_xenia_abi(self):
        out = patch_source(FIXTURE)
        body = out[out.index("KERNEL_EXPORT(0x10D"):out.index("// objects and waits")]
        self.assertNotIn("a[1]", body)
        self.assertNotIn("a[2]", body)
        self.assertIn("ObjectRef object = FindNamed(name);", body)

    def test_idempotency_and_crlf(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out), out)
        self.assertEqual(out.count(INSERT), 1)

    def test_rejects_partial_and_drifted_sdk(self):
        partial = FIXTURE.replace(
            "KERNEL_EXPORT(0xCF, NtClose)",
            "KERNEL_EXPORT(0x10D, ObOpenObjectByName) {}\nKERNEL_EXPORT(0xCF, NtClose)")
        with self.assertRaises(ValueError):
            patch_source(partial)
        with self.assertRaises(ValueError):
            patch_source("KERNEL_EXPORT(0xCF, NtClose) {}\n")

    def test_pinned_sdk_is_idempotent(self):
        if SDK_ROOT is None:
            self.skipTest("SDK root not supplied")
        path = SDK_ROOT / "runtime/kernel/xboxkrnl.cpp"
        patch_sdk(SDK_ROOT)
        once = path.read_text(encoding="utf-8")
        patch_sdk(SDK_ROOT)
        self.assertEqual(path.read_text(encoding="utf-8"), once)
        self.assertIn("KERNEL_EXPORT(0x10D, ObOpenObjectByName)", once)

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
