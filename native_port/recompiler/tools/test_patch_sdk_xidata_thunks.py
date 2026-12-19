#!/usr/bin/env python3
import sys
import unittest
from pathlib import Path

from patch_sdk_xidata_thunks import (
    GAP_INSERT, PIN, SEED_INSERT, git_blob_sha1, patch_sdk, patch_source,
)

FIXTURE = """void Analysis::SeedPointers() {
    std::vector<uint32_t> targets;
    for (auto& s : img.sections) {
        if (s.flags & xex::kExecute) continue;
    }
}

void Analysis::GapFill() {
    for (uint32_t a = lo_; a + 4 <= hi_; a += 4) {
        if (!IsCode(a)) continue;
    }
}
"""


class XidataThunkPatchTests(unittest.TestCase):
    def test_seeds_only_verified_xidata_branch_thunk_pattern(self):
        out = patch_source(FIXTURE, verify_pin=False)
        self.assertEqual(out.count(SEED_INSERT), 1)
        self.assertIn('section.name != ".xidata"', out)
        self.assertIn("section.flags & xex::kExecute", out)
        self.assertIn("CoverAt(at) == kData", out)
        self.assertIn("functions.count(at)", out)
        self.assertIn("0x3D600000u", out)
        self.assertIn("0x396B0000u", out)
        self.assertIn("0x7D6903A6u", out)
        self.assertIn("0x4E800420u", out)
        self.assertIn("targets.push_back(at);", out)
        self.assertIn("targets.push_back(destination);", out)
        self.assertIn("if (!IsCode(destination)) continue;", out)

    def test_git_blob_pin_uses_git_nul_header(self):
        self.assertEqual(
            git_blob_sha1("abc"),
            "f2ba8f84ab5c1bce84a7b441cb1959cfc7093b7f",
        )

    def test_gap_fill_does_not_decode_unclassified_xidata_data(self):
        out = patch_source(FIXTURE, verify_pin=False)
        self.assertEqual(out.count(GAP_INSERT), 1)
        self.assertIn('section->name == ".xidata" && !functions.count(a)', out)

    def test_patch_is_idempotent_and_normalizes_crlf(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"), verify_pin=False)
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out, verify_pin=False), out)
        self.assertEqual(out.count(SEED_INSERT), 1)
        self.assertEqual(out.count(GAP_INSERT), 1)

    def test_partial_or_drifted_patch_is_rejected(self):
        partial = FIXTURE.replace(
            "    std::vector<uint32_t> targets;\n",
            "    std::vector<uint32_t> targets;\n" + SEED_INSERT,
        )
        with self.assertRaises(ValueError):
            patch_source(partial, verify_pin=False)
        partial_signature = FIXTURE.replace(
            "    std::vector<uint32_t> targets;\n",
            "    std::vector<uint32_t> targets;\n"
            "    for (const auto& section : img.sections) {\n",
        )
        with self.assertRaises(ValueError):
            patch_source(partial_signature, verify_pin=False)
        changed = FIXTURE.replace("void Analysis::GapFill()", "void Analysis::GapFillChanged()")
        with self.assertRaises(ValueError):
            patch_source(changed, verify_pin=False)

    def test_pinned_sdk_source_integration_and_idempotency(self):
        sdk_args = [arg for arg in sys.argv[1:] if not arg.startswith("-") and Path(arg).is_dir()]
        if not sdk_args:
            self.skipTest("SDK root not supplied")
        root = Path(sdk_args[0])
        path = root / "tools/recomp/analysis.cpp"
        before = path.read_text(encoding="utf-8")
        if SEED_INSERT not in before:
            self.assertIn("img.Contains(im.record, kThunkSize)", before,
                          "XEX external import-thunk patch must run before .xidata patch")
            self.assertEqual(git_blob_sha1(before), PIN,
                             "Pinned XEXRecomp source differs from the reviewed post-import-patch blob")
        patch_sdk(root)
        once = path.read_text(encoding="utf-8")
        patch_sdk(root)
        twice = path.read_text(encoding="utf-8")
        self.assertEqual(once, twice)
        self.assertIn(SEED_INSERT, once)
        self.assertIn(GAP_INSERT, once)


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
