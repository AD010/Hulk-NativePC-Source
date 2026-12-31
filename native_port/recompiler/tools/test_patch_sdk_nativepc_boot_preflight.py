import sys
import unittest
from pathlib import Path

from patch_sdk_nativepc_boot_preflight import MARKER, NEW, OLD, patch_sdk, patch_source
from unittest import mock

import patch_sdk_6534_saves as native_save_patcher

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
        patched = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", patched)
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



BOOT_FIXTURE = (
    "#ifdef _WIN32\n"
    + native_save_patcher.BOOT_UNDEF_OLD + "\n"
    + "namespace kernel {\n"
    + "void Boot() {\n"
    + "    CreateSymbolicLink(link, target);\n"
    + "    BindImportVariables(img);\n"
    + "    MountDefaults(game_dir, data_dir);\n"
    + "}\n"
    + "} // namespace kernel\n"
)


class NativeSaveAndBootPreflightCompositionTests(unittest.TestCase):
    def _with_pinned_fixture_hash(self):
        def fixture_hash(source):
            return (native_save_patcher.BOOT_PIN
                    if source == BOOT_FIXTURE else "0" * 40)
        return mock.patch.object(
            native_save_patcher, "blob_hash", side_effect=fixture_hash)

    def test_save_patch_and_later_preflight_patch_are_reconfigure_idempotent(self):
        with self._with_pinned_fixture_hash():
            save_once = native_save_patcher.patch_boot(BOOT_FIXTURE)
            preflight_once = patch_source(save_once)
            save_twice = native_save_patcher.patch_boot(preflight_once)
            preflight_twice = patch_source(save_twice)

        self.assertEqual(save_twice, save_once)
        self.assertEqual(preflight_twice, preflight_once)
        self.assertEqual(preflight_twice.count(MARKER), 1)
        self.assertIn("CreateKernelSymbolicLink(link, target);", preflight_twice)
        self.assertNotIn("#undef CreateSymbolicLink", preflight_twice)
        self.assertEqual(preflight_twice.count(native_save_patcher.BOOT_UNDEF_NEW), 1)
        self.assertEqual(preflight_twice.count(native_save_patcher.BOOT_UNDEF_OLD), 0)
        self.assertEqual(len(native_save_patcher.SYMBOLIC_LINK_CALL_NEW_RE.findall(preflight_twice)), 1)
        self.assertEqual(len(native_save_patcher.SYMBOLIC_LINK_CALL_OLD_RE.findall(preflight_twice)), 0)

    def test_save_patch_rejects_a_modified_downstream_preflight(self):
        with self._with_pinned_fixture_hash():
            save_once = native_save_patcher.patch_boot(BOOT_FIXTURE)
            preflight_once = patch_source(save_once)
            edited = preflight_once.replace(
                "if (avpack != 8u)", "if (avpack != 7u)")
            self.assertNotEqual(edited, preflight_once)
            with self.assertRaises(ValueError):
                native_save_patcher.patch_boot(edited)

    def test_save_patch_rejects_an_orphan_preflight_block(self):
        with self._with_pinned_fixture_hash():
            save_once = native_save_patcher.patch_boot(BOOT_FIXTURE)
            orphan = save_once + NEW
            with self.assertRaises(ValueError):
                native_save_patcher.patch_boot(orphan)


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
