#!/usr/bin/env python3
"""Protect the single-executable NativePC package layout."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


class NativePcFolderLayoutTests(unittest.TestCase):
    def test_direct_runtime_discovers_embedded_guest_and_assets_folders(self):
        patch = (ROOT / "xexrecomp_port/tools/patch_sdk_static_dispatch.py").read_text(encoding="utf-8")
        host = (ROOT / "xexrecomp_port/src/common/hulk_native_eor_host.cpp").read_text(encoding="utf-8")
        image = (ROOT / "xexrecomp_port/src/common/hulk_builtin_guest_image.cpp").read_text(encoding="utf-8")
        self.assertIn('fs::path assets = FindFolder("assets");', patch)
        self.assertIn('game = {assets, {}, {}, nullptr};', patch)
        self.assertIn("incredible_hulk.exe", patch)
        self.assertIn('const auto assets=app::ExeDir()/L"assets";', host)
        self.assertIn('const auto source=app::ExeDir()/L"eor_offline";', host)
        game_info = (ROOT / "xexrecomp_port/src/common/game_info.cpp").read_text(encoding="utf-8")
        self.assertIn("assets folder beside incredible_hulk.exe", game_info)
        self.assertNotIn("assets folder beside HulkXexNative.exe", game_info)
        self.assertIn("HULK_PC_GUEST_IMAGE", image)
        self.assertIn("authenticated USA image resource", image)
        self.assertNotIn("HulkXexNative.exe", patch)

    def test_direct_package_contains_one_exe_and_no_runtime_xex(self):
        package = (ROOT / "xexrecomp_port/tools/package_runtime.py").read_text(encoding="utf-8")
        builder = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        self.assertIn("'incredible_hulk.exe'", package)
        self.assertIn("assets/", package)
        self.assertIn("eor_offline/", package)
        self.assertIn("NATIVEPC-MANIFEST.json", package)
        self.assertIn("--verify-archive", package)
        self.assertIn("HulkXexNative.exe", package)
        self.assertIn("default.xex", builder)
        self.assertNotIn("default.xex", package)
        self.assertIn("HulkXexNative.exe", builder)


if __name__ == "__main__":
    unittest.main()
