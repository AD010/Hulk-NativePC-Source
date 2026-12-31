import sys
import unittest
from pathlib import Path

from patch_sdk_nativepc_boot_preflight import MARKER, NEW, OLD, patch_sdk, patch_source

FIXTURE = """    BindImportVariables(img);
    MountDefaults(game_dir, data_dir);"""


class NativePcBootPreflightTests(unittest.TestCase):
    def test_requires_real_xam_import_and_registered_handler(self):
        patched = patch_source(FIXTURE)
        self.assertIn("LibraryFromName(library.name.c_str()) != Library::Xam", patched)
        self.assertIn("import.function && import.ordinal == 0x03CB", patched)
        self.assertIn("FindExport(Library::Xam, 0x03CB)", patched)
        self.assertIn("PPCContext probe{};", patched)
        self.assertIn("xget_avpack(probe, g_base);", patched)
        self.assertIn('LOGR("[HULK/NATIVEPC-BOOT] XGetAVPack registration preflight=%u", avpack);', patched)
        self.assertIn("if (avpack != 8u)", patched)
        self.assertEqual(patch_source(patched), patched)

    def test_rejects_missing_ambiguous_and_partial_anchors(self):
        with self.assertRaises(ValueError):
            patch_source(FIXTURE.replace("BindImportVariables(img);", "BindImportVariables(other);"))
        with self.assertRaises(ValueError):
            patch_source(FIXTURE + OLD)
        with self.assertRaises(ValueError):
            patch_source(FIXTURE.replace("MountDefaults(game_dir, data_dir);", "OtherCall();"))
        with self.assertRaises(ValueError):
            patch_source(FIXTURE.replace("BindImportVariables(img);", MARKER))

    def test_crlf_normalization_and_idempotence(self):
        patched = patch_source(FIXTURE.replace("\\n", "\\r\\n"))
        self.assertNotIn("\\r", patched)
        self.assertEqual(patch_source(patched), patched)

    def test_pinned_sdk_patch_is_idempotent(self):
        roots = [Path(arg) for arg in sys.argv[1:] if Path(arg).is_dir()]
        if not roots:
            self.skipTest("SDK root not supplied")
        root = roots[0]
        path = root / "runtime/kernel/boot.cpp"
        patch_sdk(root)
        once = path.read_text(encoding="utf-8")
        patch_sdk(root)
        self.assertEqual(path.read_text(encoding="utf-8"), once)
        self.assertEqual(once.count(MARKER), 1)
        self.assertIn(NEW, once)


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
