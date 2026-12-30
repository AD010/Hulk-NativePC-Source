#!/usr/bin/env python3
"""Regression tests for the pinned-USA content-thumbnail XAM exports."""
from __future__ import annotations

import re
import sys
import unittest
from pathlib import Path

SDK_ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else None

from patch_sdk_usa_content_imports import MARKER, THUMB_NEW, patch_sdk, patch_source

FIXTURE = """namespace kernel {
constexpr uint32_t kFileNameChars = 42;
XAM_EXPORT(0x260, XamContentSetThumbnail) { return Complete(a[4], kErrorSuccess); }
}
"""


class ContentImportPatchTests(unittest.TestCase):
    def test_adds_thumbnail_storage_and_two_exact_exports(self):
        out = patch_source(FIXTURE)
        self.assertIn('constexpr char kContentThumbnail[] = ".thumbnail";', out)
        self.assertEqual(out.count("XAM_EXPORT(0x260, XamContentSetThumbnail)"), 1)
        self.assertEqual(out.count(MARKER), 1)
        self.assertIn("PackageFolder(a[0], a[1], false)", out)
        self.assertIn("Complete(a[4], kErrorPathNotFound)", out)
        self.assertIn("W32(a[3], uint32_t(image.size()));", out)
        self.assertIn("if (room < image.size())", out)
        self.assertIn("Complete(a[4], kErrorInsufficientBuffer)", out)

    def test_idempotency_and_crlf(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out), out)
        self.assertEqual(out.count(THUMB_NEW), 1)

    def test_partial_or_conflicting_patch_fails(self):
        with self.assertRaises(ValueError):
            patch_source(FIXTURE + "\nXAM_EXPORT(0x261, XamContentGetThumbnail) {}\n")
        with self.assertRaises(ValueError):
            patch_source(FIXTURE.replace("kFileNameChars = 42", "kFileNameChars = 43"))

    def test_sdk_integration_is_unique(self):
        if SDK_ROOT is None:
            self.skipTest("SDK root not supplied")
        root = SDK_ROOT
        patch_sdk(root)
        patch_sdk(root)
        path = root / "runtime/xam/content.cpp"
        source = path.read_text(encoding="utf-8")
        source_no_comments = re.sub(r"/\*.*?\*/|//[^\n]*", "", source, flags=re.S)
        self.assertEqual(source_no_comments.count(MARKER), 1)
        self.assertEqual(source_no_comments.count("XAM_EXPORT(0x260, XamContentSetThumbnail)"), 1)


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
