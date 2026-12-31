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
    BOOT_OLD,
    BOOT_NEW,
    BOOT_MARKER,
    patch_boot_source,
)

FIXTURE = """#include "xam/xam.h"
namespace xam {
XAM_EXPORT(0x3CD, XGetLanguage) { return app::BootLanguage(); }
XAM_EXPORT(0x3CC, XGetGameRegion) { return 0xFF; }  // North America
XAM_EXPORT(0x3CB, XGetAVPack) { return 1; }  // component, high definition
XAM_EXPORT(0x1A9, XamLoaderTerminateTitle) { Shutdown(0); }
}
"""

BOOT_FIXTURE = """    BindImportVariables(img);
    MountDefaults(game_dir, data_dir);"""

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


    def test_boot_preflight_requires_real_xam_import_and_registered_handler(self):
        patched = patch_boot_source(BOOT_FIXTURE)
        self.assertIn("LibraryFromName(library.name.c_str()) != Library::Xam", patched)
        self.assertIn("import.function && import.ordinal == 0x03CB", patched)
        self.assertIn("FindExport(Library::Xam, 0x03CB)", patched)
        self.assertIn("PPCContext probe{};", patched)
        self.assertIn("xget_avpack(probe, g_base);", patched)
        self.assertIn('LOGR("[HULK/NATIVEPC-BOOT] XGetAVPack registration preflight=%u", avpack);', patched)
        self.assertIn("if (avpack != 8u)", patched)
        self.assertEqual(patch_boot_source(patched), patched)

    def test_boot_preflight_rejects_drift_partial_and_duplicate_patch(self):
        with self.assertRaises(ValueError):
            patch_boot_source(BOOT_FIXTURE.replace("BindImportVariables(img);", "BindImportVariables(other);"))
        with self.assertRaises(ValueError):
            patch_boot_source(BOOT_FIXTURE + BOOT_NEW)
        with self.assertRaises(ValueError):
            patch_boot_source(BOOT_FIXTURE.replace("MountDefaults(game_dir, data_dir);", "OtherCall();"))

    def test_pinned_sdk_patch_is_idempotent(self):
        roots=[Path(arg) for arg in sys.argv[1:] if Path(arg).is_dir()]
        if not roots:
            self.skipTest("SDK root not supplied")
        root=roots[0]
        xam_path=root/"runtime/xam/xam.cpp"
        boot_path=root/"runtime/kernel/boot.cpp"
        patch_sdk(root)
        xam_once=xam_path.read_text(encoding="utf-8")
        boot_once=boot_path.read_text(encoding="utf-8")
        patch_sdk(root)
        self.assertEqual(xam_path.read_text(encoding="utf-8"),xam_once)
        self.assertEqual(boot_path.read_text(encoding="utf-8"),boot_once)
        self.assertIn(NEW_LANGUAGE,xam_once)
        self.assertIn(NEW_AVPACK,xam_once)
        self.assertIn(NEW_TERMINATE,xam_once)
        self.assertIn(BOOT_NEW,boot_once)
        self.assertEqual(boot_once.count(BOOT_MARKER),1)

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
