import sys
import unittest
from pathlib import Path

from patch_sdk_hulk_xconfig import (
    FUNCTION_NEW,
    FUNCTION_OLD,
    LANGUAGE_OLD,
    LANGUAGE_NEW,
    VIDEO_MARKER,
    patch_sdk,
    patch_source,
)


FIXTURE = LANGUAGE_OLD + "\n" + FUNCTION_OLD + "\n"


class HulkXConfigPatchTests(unittest.TestCase):
    def test_video_flags_are_not_silently_zeroed(self):
        out = patch_source(FIXTURE)
        self.assertIn(LANGUAGE_NEW, out)
        self.assertIn("constexpr uint32_t kVideoFlags = 0x00040000u;", out)
        self.assertIn("constexpr uint32_t kInvalidParameter3 = 0xC00000F1u;", out)
        self.assertIn('LOGR("ExGetXConfigSetting category 3 setting 10 -> %08X (size=%u callsite=%08X)",', out)
        self.assertIn("kVideoFlags, size, uint32_t(ctx.lr) - 4u);", out)
        self.assertIn("W32(a[2], kVideoFlags);", out)
        self.assertIn("if (size < 4u)", out)
        self.assertIn("return kBufferTooSmall;", out)
        self.assertIn("return kInvalidParameter3;", out)
        self.assertIn("if (a[4]) W16(a[4], 4);", out)
        self.assertEqual(out.count(VIDEO_MARKER), 1)

    def test_existing_language_behavior_and_other_setting_fallback_remain(self):
        out = patch_source(FIXTURE)
        self.assertIn("W32(a[2], app::BootLanguage());", out)
        self.assertIn("LOGR(\"ExGetXConfigSetting category %u setting %u, %u bytes read as zero\", category, setting, size);", out)
        self.assertIn("if (a[2]) std::memset(HostPtr(a[2]), 0, size);", out)

    def test_idempotent_and_rejects_partial_or_drifted_sdk_source(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out), out)
        partial = FIXTURE.replace(LANGUAGE_OLD, LANGUAGE_NEW)
        with self.assertRaises(ValueError):
            patch_source(partial)
        changed = FIXTURE.replace("size = a[3] & 0xFFFF", "size = a[2] & 0xFFFF")
        with self.assertRaises(ValueError):
            patch_source(changed)

    def test_pinned_sdk_patch_is_idempotent(self):
        roots = [Path(arg) for arg in sys.argv[1:] if Path(arg).is_dir()]
        if not roots:
            self.skipTest("SDK root not supplied")
        root = roots[0]
        path = root / "runtime/kernel/xboxkrnl.cpp"
        patch_sdk(root)
        once = path.read_text(encoding="utf-8")
        patch_sdk(root)
        self.assertEqual(path.read_text(encoding="utf-8"), once)
        self.assertIn(FUNCTION_NEW, once)


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
