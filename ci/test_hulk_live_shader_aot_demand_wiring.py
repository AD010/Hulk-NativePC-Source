#!/usr/bin/env python3
"""Regression for the real Windows startup -> live ShaderEffects AOT-demand path."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


def read(path: str) -> str:
    return (ROOT / path).read_text(encoding="utf-8")


class LiveShaderAotDemandWiringTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.header = read("native_port/src/eor_xdk_hook_bridge.h")
        cls.bridge = read("native_port/src/eor_xdk_hook_bridge.cpp")
        cls.app = read("native_port/src/incredible_hulk_app.h")
        cls.pack = read("ci/stage_hulk_private_eor_pack.py")
        cls.compiler = read("ci/hulk_eor_first_present_aot.py")

    def test_public_bridge_declares_private_demand_path_installer(self):
        declaration = (
            "void InstallOriginalEorMaterialCandidateIndexPath(\n"
            "    const std::filesystem::path& private_source_index);"
        )
        self.assertIn(declaration, self.header)
        self.assertIn("void InstallOriginalEorMaterialCandidateIndexPath(", self.bridge)

    def test_bridge_maps_authenticated_candidate_bank_to_heorreq1(self):
        start = self.bridge.index(
            "void InstallOriginalEorMaterialCandidateIndexPath("
        )
        end = self.bridge.index(
            "bool HasVerifiedOriginalShaderCaptureIndex()", start
        )
        body = self.bridge[start:end]
        self.assertIn("g_original_material_candidate_index=private_source_index", body)
        self.assertIn('private_source_index.parent_path()/"HEORREQ1.txt"', body)
        self.assertIn("g_original_shader_aot_requests.clear()", body)
        self.assertIn("g_last_incremental_spirv_file.clear()", body)

    def test_windows_game_startup_installs_candidate_index_before_vulkan_worker(self):
        asset_root = self.app.index(
            "hulk::eor::xdk::InstallOriginalEorGameAssetRoot(eor_original_game_root_)"
        )
        candidate_path = self.app.index(
            'const auto private_candidate_index=eor_source_pack_root_/"HEORCND1.bin"'
        )
        install = self.app.index(
            "hulk::eor::xdk::InstallOriginalEorMaterialCandidateIndexPath("
        )
        worker = self.app.index("hulk::NativeXInitialize(")
        self.assertLess(asset_root, candidate_path)
        self.assertLess(candidate_path, install)
        self.assertLess(install, worker)
        self.assertIn("HEORREQ1.txt", self.app)
        self.assertIn("full_archive_coverage={}", self.app)
        self.assertIn("live incremental shader requests disabled", self.app)

    def test_heorcnd1_is_a_pinned_pack_member_not_a_synthetic_runtime_guess(self):
        self.assertIn("'eor_offline/HEORCND1.bin':", self.pack)
        self.assertIn("'HEORCND1.bin'", self.pack)
        material_builder = read("ci/hulk_eor_material_candidate_bank.py")
        self.assertIn('"draw_ownership_verified": False', material_builder)
        self.assertIn('"native_vulkan_frame_verified": False', material_builder)
        self.assertIn("private HEORCND1", self.app)

    def test_heorreq1_writer_requires_same_draw_authentic_shader_effect_pair(self):
        start = self.bridge.rindex(
            "void RecordObservedOriginalAotPairDemand(uint64_t sequence"
        )
        end = self.bridge.index(
            "bool AdoptNewPrivateOriginalSpirvIfSafe(", start
        )
        body = self.bridge[start:end]
        for required in (
            "g_original_shader_aot_demand_path.empty()",
            "draw.observed_live_eor_effect_pass",
            "draw.observed_live_vertex_shader_header",
            "draw.observed_live_pixel_shader_header",
            "ResolveOriginalLiveXdkShaderSource",
            "catalog->HasPair(effect.effect_hash,effect.pass_index,*vs,*ps)",
            "private_file<<effect<<\":\"<<pass",
        ):
            self.assertIn(required, body)
        self.assertIn("InstallVerifiedSourceShaderPackFromDirectory(root)", self.bridge)

    def test_private_aot_watcher_consumes_only_real_heorreq1_passes(self):
        self.assertIn("--observed-passes", self.compiler)
        self.assertIn("--watch", self.compiler)
        self.assertIn("_observed_original_passes(", self.compiler)
        self.assertIn("compile_prepared_bank(", self.compiler)
        self.assertIn('"first_onscreen_game_frame_verified":False', self.compiler)

    def test_complete_aot_bank_still_bypasses_incremental_demand(self):
        self.assertIn("shaders->HasFullArchiveCoverage()", self.bridge)
        self.assertIn("archive_coverage={}", self.app)
        # Keep this guard formatting-independent while requiring the complete
        # verified AOT source-pack installer to remain behind all three owners.
        self.assertRegex(
            self.app,
            r"if\\s*\\(\\s*eor_aot_\\s*&&\\s*eor_effects_\\s*&&\\s*eor_reflection_\\s*&&"
            r"\\s*!hulk::eor::xdk::InstallVerifiedSourceShaderPack\\(",
        )


if __name__ == "__main__":
    unittest.main(verbosity=2)
