#!/usr/bin/env python3
from __future__ import annotations

import sys
import unittest
from pathlib import Path

from patch_sdk_xex_pe_mapping import (
    INCLUDE_NEW,
    LOAD_NEW,
    LOAD_OLD,
    SOURCE_BLOB,
    git_blob_sha,
    patch_source,
)


class XexPeFileImagePatchTests(unittest.TestCase):
    def source(self) -> str:
        return (
            '#include "xex/xex.h"\n\n'
            'bool Image::Load(const std::vector<uint8_t>& file, std::string& error) {\n'
            + LOAD_OLD + '\n'
            '    return true;\n'
            '}\n'
        )

    def test_github_blob_hash_uses_git_blob_header(self):
        self.assertEqual(git_blob_sha(""), "e69de29bb2d1d6434b8b29ae775ad8c2e48c5391")
        self.assertEqual(git_blob_sha("abc"), "f2ba8f84ab5c1bce84a7b441cb1959cfc7093b7f")
        self.assertRegex(SOURCE_BLOB, r"^[0-9a-f]{40}$")

    def test_raw_file_image_is_replaced_with_section_mapped_image(self):
        patched = patch_source(self.source(), require_pinned_blob=False)
        self.assertEqual(patched.count(INCLUDE_NEW), 1)
        self.assertEqual(patched.count(LOAD_NEW), 1)
        self.assertNotIn(LOAD_OLD, patched)
        self.assertIn("MapPeFileImageToLoadedImage", patched)
        self.assertIn("RestoreXexImportRecordSlots", patched)
        self.assertIn("const auto pe_file_image = memory", patched)
        self.assertIn("r.U32(security + kImageSize)", patched)

    def test_patch_is_idempotent(self):
        once = patch_source(self.source(), require_pinned_blob=False)
        self.assertEqual(patch_source(once), once)

    def test_source_drift_and_duplicate_anchors_fail_closed(self):
        with self.assertRaisesRegex(ValueError, "anchor"):
            patch_source(self.source().replace(LOAD_OLD, LOAD_OLD + "\n" + LOAD_OLD),
                         require_pinned_blob=False)
        with self.assertRaisesRegex(ValueError, "blob"):
            patch_source(self.source())

    def test_already_patched_state_must_be_complete(self):
        once = patch_source(self.source(), require_pinned_blob=False)
        with self.assertRaisesRegex(ValueError, "partially or inconsistently"):
            patch_source(once.replace(LOAD_NEW, LOAD_OLD))


def verify_sdk_tree(sdk_root: Path) -> None:
    source = (sdk_root / "runtime/xex/xex.cpp").read_text(encoding="utf-8")
    if source.count(INCLUDE_NEW) != 1 or source.count(LOAD_NEW) != 1 or LOAD_OLD in source or "RestoreXexImportRecordSlots" not in source:
        raise AssertionError("pinned XEX SDK did not retain the exact PE file-image mapping patch")


if __name__ == "__main__":
    if len(sys.argv) > 1:
        verify_sdk_tree(Path(sys.argv.pop(1)))
    unittest.main()
