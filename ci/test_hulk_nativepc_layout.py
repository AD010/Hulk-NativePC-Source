#!/usr/bin/env python3
"""Protect the single-executable NativePC package layout."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
WORKFLOW = ROOT / ".github" / "workflows" / "hulk-free-windows.yml"


class NativePcFolderLayoutTests(unittest.TestCase):
    def test_direct_runtime_discovers_embedded_guest_and_authenticated_usa_index(self):
        patch = (ROOT / "native_port/recompiler/tools/patch_sdk_static_dispatch.py").read_text(encoding="utf-8")
        host = (ROOT / "native_port/recompiler/src/common/hulk_native_eor_host.cpp").read_text(encoding="utf-8")
        image = (ROOT / "native_port/recompiler/src/common/hulk_builtin_guest_image.cpp").read_text(encoding="utf-8")
        self.assertIn('hulk::assets::LocateOrSelectGameData(', patch)
        self.assertIn('rex::cvar::Query<std::string>("game_data_root")', patch)
        self.assertIn('#include "eor_native_archive_source.h"', patch)
        self.assertIn("FindPinnedUsaIndex(candidate).has_value()", patch)
        self.assertNotIn("FindTextureArchives(candidate)", patch)
        self.assertIn('FindFolder("assets")', patch)
        self.assertIn('game = {*game_root, {}, {}, nullptr};', patch)
        self.assertNotIn('fs::path assets = FindFolder("assets");', patch)
        self.assertNotIn('game = {assets, {}, {}, nullptr};', patch)
        self.assertIn("incredible_hulk.exe", patch)
        self.assertIn("ResolveOriginalEorAssetRoot(hwnd)", host)
        self.assertIn('rex::cvar::Query<std::string>("game_data_root")', host)
        self.assertIn("hulk::assets::LocateOrSelectGameData(", host)
        self.assertIn("hulk::eor::source::FindPinnedUsaIndex(root)", host)
        self.assertIn("FindPinnedUsaIndex(candidate).has_value()", host)
        self.assertNotIn("FindTextureArchives", host)
        asset_header = (ROOT / "native_port/src/assets_locator.h").read_text(encoding="utf-8")
        asset_locator = (ROOT / "native_port/src/assets_locator.cpp").read_text(encoding="utf-8")
        self.assertIn("validate_data_root", asset_header)
        self.assertIn("const auto acceptable=", asset_locator)
        self.assertIn("SelectUsaIndex(services.validate_data_root)", asset_locator)
        layout = (ROOT / "native_port/src/native_game_data_root_layout.h").read_text(encoding="utf-8")
        self.assertIn('root/"INDEX.IND"', layout)
        self.assertIn("NormalizeGameRoot", layout)
        self.assertIn("hulk::assets::layout::NormalizeGameRoot(", asset_locator)
        self.assertIn("PublishGameDataRoot(candidate,config_toml,services)", asset_locator)
        self.assertIn("std::filesystem::current_path(cwd_error)", asset_locator)
        self.assertIn("hulk::assets::layout::GameRootCandidates(", asset_locator)
        self.assertIn('working_dir/"game"', layout)
        self.assertIn('working_dir.parent_path()/"game"', layout)
        self.assertIn("The USA INDEX.IND is valid, but this folder does not contain the required original game resources", asset_locator)
        self.assertNotIn("GetOpenFileNameW(&request)", host)
        self.assertIn('const auto source=app::ExeDir()/L"eor_offline";', host)
        game_info = (ROOT / "native_port/recompiler/src/common/game_info.cpp").read_text(encoding="utf-8")
        self.assertIn("Select the original USA INDEX.IND", game_info)
        self.assertNotIn("assets folder beside HulkXexNative.exe", game_info)
        self.assertIn("HULK_PC_GUEST_IMAGE", image)
        self.assertIn("authenticated USA image resource", image)
        self.assertNotIn("HulkXexNative.exe", patch)

    def test_recompiler_is_nested_under_native_port(self):
        self.assertFalse((ROOT / "xexrecomp_port").exists())
        module = ROOT / "native_port/recompiler"
        self.assertTrue((module / "CMakeLists.txt").is_file())
        cmake = (module / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn('add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/.."', cmake)
        self.assertNotIn("../native_port/src", cmake)
        self.assertIn("native_port/recompiler/**", WORKFLOW.read_text(encoding="utf-8"))

    def test_recompiler_sdk_tests_use_nativeport_relative_headers(self):
        source = (ROOT / "native_port/recompiler/tests/bound_index_sdk_test.cpp").read_text(encoding="utf-8")
        self.assertIn('#include "../../src/eor_engine_index_allocation.h"', source)
        self.assertNotIn("../../native_port/", source)

    def test_direct_package_contains_one_exe_and_no_runtime_xex(self):
        package = (ROOT / "native_port/recompiler/tools/package_runtime.py").read_text(encoding="utf-8")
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
