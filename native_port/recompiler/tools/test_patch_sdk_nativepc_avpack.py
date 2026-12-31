import sys
import unittest
from pathlib import Path
from patch_sdk_nativepc_avpack import (
    AVPACK_VALUES_ACCEPTED_BY_USA_STARTUP,
    HDMI_AVPACK,
    LEGACY_NEW_AVPACK,
    NEW_AVPACK,
    NEW_LANGUAGE,
    NEW_TERMINATE,
    OLD_AVPACK,
    OLD_LANGUAGE,
    OLD_TERMINATE,
    patch_sdk,
    patch_source,
)

FIXTURE = """#include "xam/xam.h"
namespace xam {
XAM_EXPORT(0x3CD, XGetLanguage) { return app::BootLanguage(); }
XAM_EXPORT(0x3CC, XGetGameRegion) { return 0xFF; }  // North America
XAM_EXPORT(0x3CB, XGetAVPack) { return 1; }  // component, high definition
XAM_EXPORT(0x1A9, XamLoaderTerminateTitle) { Shutdown(0); }
}
"""


class NativePcAvPackPatchTests(unittest.TestCase):
    def test_fixture_has_exact_startup_exports(self):
        self.assertEqual(FIXTURE.count(OLD_LANGUAGE),1)
        self.assertEqual(FIXTURE.count(OLD_AVPACK),1)
        self.assertEqual(FIXTURE.count(OLD_TERMINATE),1)

    def test_hdmi_is_in_the_original_us_title_accepted_set(self):
        self.assertEqual(AVPACK_VALUES_ACCEPTED_BY_USA_STARTUP,(3,6,8,4))
        self.assertEqual(HDMI_AVPACK,8)
        self.assertIn(HDMI_AVPACK,AVPACK_VALUES_ACCEPTED_BY_USA_STARTUP)

    def test_installs_runtime_diagnostics_without_changing_boot_language(self):
        updated=patch_source(FIXTURE)
        self.assertIn("const auto language = app::BootLanguage();",updated)
        self.assertIn('LOGR("XGetLanguage -> %u", uint32_t(language));',updated)
        self.assertIn("return language;",updated)
        self.assertIn("constexpr uint32_t kNativePcHdmiAvPack = 8;",updated)
        self.assertIn('LOGR("XGetAVPack -> %u (NativePC digital desktop HDMI)", kNativePcHdmiAvPack);',updated)
        self.assertIn("return kNativePcHdmiAvPack;",updated)
        self.assertIn('LOGR("XamLoaderTerminateTitle invoked; clean title shutdown follows");',updated)
        self.assertEqual(updated.count(NEW_LANGUAGE),1)
        self.assertEqual(updated.count(NEW_AVPACK),1)
        self.assertEqual(updated.count(NEW_TERMINATE),1)

    def test_migrates_previous_simple_avpack_patch(self):
        previous=FIXTURE.replace(OLD_AVPACK,LEGACY_NEW_AVPACK)
        updated=patch_source(previous)
        self.assertIn(NEW_AVPACK,updated)
        self.assertNotIn(LEGACY_NEW_AVPACK,updated)

    def test_rejects_drift_partial_and_duplicate_patches(self):
        with self.assertRaises(ValueError):
            patch_source(FIXTURE.replace("return 1;","return 0;"))
        with self.assertRaises(ValueError):
            patch_source(FIXTURE + NEW_AVPACK + "\n")
        partial=FIXTURE.replace(OLD_LANGUAGE,NEW_LANGUAGE)
        with self.assertRaises(ValueError):
            patch_source(partial)

    def test_crlf_normalization_and_idempotence(self):
        once=patch_source(FIXTURE.replace("\n","\r\n"))
        self.assertNotIn("\r",once)
        self.assertEqual(patch_source(once),once)

    def test_pinned_sdk_patch_is_idempotent(self):
        roots = [Path(arg) for arg in sys.argv[1:] if Path(arg).is_dir()]
        if not roots:
            self.skipTest("SDK root not supplied")
        root = roots[0]
        path = root / "runtime/xam/xam.cpp"
        patch_sdk(root)
        once = path.read_text(encoding="utf-8")
        patch_sdk(root)
        self.assertEqual(path.read_text(encoding="utf-8"), once)
        self.assertIn(NEW_LANGUAGE, once)
        self.assertIn(NEW_AVPACK, once)
        self.assertIn(NEW_TERMINATE, once)

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
