#!/usr/bin/env python3
import sys
import unittest
from pathlib import Path

from patch_sdk_ffmpeg_pin import (
    DECLARE_NEW, DECLARE_OLD, FFMPEG_SHA256, FFMPEG_URL, patch_sdk, patch_source,
)

FIXTURE = """include(FetchContent)
FetchContent_Declare(ffmpeg
    URL https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-n8.1-latest-win64-lgpl-shared-8.1.zip)
FetchContent_Declare(dxc
    URL https://example.invalid/dxc.zip
    URL_HASH SHA256=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(ffmpeg dxc)
"""

SDK_ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 else None

class FfmpegPinTests(unittest.TestCase):
    def test_replaces_mutable_latest_with_versioned_lgpl_asset_and_hash(self):
        out = patch_source(FIXTURE)
        self.assertEqual(out.count(DECLARE_NEW), 1)
        self.assertNotIn("releases/download/latest/", out)
        self.assertIn("autobuild-2026-12-30-12-43", out)
        self.assertIn("ffmpeg-n8.1.4-54-gc9f829d653-win64-lgpl-shared-8.1.zip", out)
        self.assertIn("URL_HASH SHA256=" + FFMPEG_SHA256, out)
        self.assertEqual(FFMPEG_SHA256, "49bb8e697667f0373ece75c10996d8ee6702017eda3c00d30167641a59c8efcc")
        self.assertEqual(len(FFMPEG_SHA256), 64)
        self.assertTrue(FFMPEG_URL.startswith("https://github.com/FFmpeg-Builds/"))

    def test_ignores_neighboring_dxc_hash_while_pinning_ffmpeg(self):
        out = patch_source(FIXTURE)
        self.assertEqual(out.count(DECLARE_NEW), 1)
        self.assertIn(
            "URL_HASH SHA256=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
            out,
        )
        self.assertEqual(out.count("URL_HASH SHA256="), 2)

    def test_preserves_fetchcontent_order_and_declares_extract_timestamp(self):
        out = patch_source(FIXTURE)
        self.assertLess(out.index("FetchContent_Declare(ffmpeg"), out.index("FetchContent_MakeAvailable("))
        self.assertIn("FetchContent_MakeAvailable(ffmpeg dxc)", out)
        self.assertIn("DOWNLOAD_EXTRACT_TIMESTAMP TRUE", out)

    def test_idempotent_and_crlf_normalized(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out), out)
        self.assertEqual(out.count(DECLARE_NEW), 1)

    def test_rejects_changed_or_partially_pinned_sources(self):
        with self.assertRaises(ValueError):
            patch_source(FIXTURE.replace("BtbN/FFmpeg-Builds", "unknown/FFmpeg-Builds"))
        partial = FIXTURE.replace(
            DECLARE_OLD,
            "FetchContent_Declare(ffmpeg\n    URL https://example.invalid/ffmpeg.zip\n    URL_HASH SHA256=deadbeef)"
        )
        with self.assertRaises(ValueError):
            patch_source(partial)

    def test_pinned_sdk_patch_is_idempotent(self):
        if SDK_ROOT is None:
            self.skipTest("SDK root not supplied")
        path = SDK_ROOT / "cmake/XexRecomp.cmake"
        patch_sdk(SDK_ROOT)
        once = path.read_text(encoding="utf-8")
        patch_sdk(SDK_ROOT)
        self.assertEqual(path.read_text(encoding="utf-8"), once)
        self.assertEqual(once.count(DECLARE_NEW), 1)
        self.assertNotIn("releases/download/latest/ffmpeg-n8.1-latest", once)

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
