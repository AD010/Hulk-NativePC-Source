#!/usr/bin/env python3
"""Enforce the no-XEX NativePC host-validation build boundary."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
WORKFLOW_PATH = ROOT / ".github" / "workflows" / "hulk-free-windows.yml"
CMAKE_PATH = ROOT / "native_port" / "CMakeLists.txt"


def native_port_job(workflow: str) -> str:
    start = workflow.index("  native_host:")
    end = workflow.index("  pc2008_asi:", start)
    return workflow[start:end]


class NativePcZeroXboxWorkflowTests(unittest.TestCase):
    def test_nativepc_job_never_downloads_or_stages_a_default_xex(self):
        workflow = native_port_job(WORKFLOW_PATH.read_text(encoding="utf-8"))
        for forbidden in (
            "default.xex",
            "HULK_PINNED_XEX_SHA256",
            "GameXex",
            "build_hulk_nativepc_direct.ps1",
            "Hulk_PC_GUEST_IMAGE",
            "recompile_incredible_hulk",
            "XEXRecomp",
        ):
            with self.subTest(forbidden=forbidden):
                self.assertNotIn(forbidden.casefold(), workflow.casefold())

    def test_nativepc_job_is_validation_only_and_never_publishes_a_game_zip(self):
        workflow = native_port_job(WORKFLOW_PATH.read_text(encoding="utf-8"))
        self.assertIn("no game EXE", workflow)
        self.assertIn("-DHULK_NATIVE_EOR_PC_GPU_ONLY=ON", workflow)
        self.assertIn("hulk_eor_win32_vulkan_host", workflow)
        self.assertIn("hulk_eor_native_pc_gpu", workflow)
        self.assertIn("eor_native_pc_game_data_test", workflow)
        self.assertIn("eor_native_pc_game_runtime_link_test", workflow)
        self.assertIn("eor_native_pc_archive_source_test", workflow)
        self.assertIn("eor_native_pc_aot_shader_bank_test", workflow)
        self.assertIn("eor_native_pc_achievement_store_test", workflow)
        self.assertIn(
            "eor_native_(havok_.*_test|pc_.*_test|lod_test|scene_submission_test|world_stream_test)' --output-on-failure",
            workflow,
        )
        for target in (
            "eor_native_lod_test",
            "eor_native_scene_submission_test",
            "eor_native_world_stream_test",
        ):
            self.assertIn(target, workflow)
        self.assertNotIn("hulk_eor_native_gpu", workflow)
        # Offline conversion remains available, but its tools are never linked
        # into the PC runtime or shipped executable.
        self.assertIn("HULK_NATIVE_RESOURCE_EXPORT_ONLY=ON", workflow)
        for target in (
            "hulk_export_native_models",
            "hulk_export_native_textures",
            "eor_native_pc_package_test",
            "eor_native_pc_texture_package_test",
            "eor_native_dds_export_test",
            "eor_original_texture_packed_uncompressed_test",
        ):
            self.assertIn(target, workflow)
        self.assertIn("ctest --test-dir $resourceBuild -C Release --output-on-failure", workflow)
        for forbidden in (
            "OutputZip",
            "Hulk-NativePC-Vulkan-PresentFix",
            "gh release upload",
            "Verify final private NativePC package",
        ):
            with self.subTest(forbidden=forbidden):
                self.assertNotIn(forbidden.casefold(), workflow.casefold())

    def test_retired_builder_contains_no_legacy_guest_or_xbox_build_path(self):
        builder = (
            ROOT / "ci" / "build_hulk_nativepc_direct.ps1"
        ).read_text(encoding="utf-8")
        self.assertEqual(
            builder.splitlines(),
            [
                "[CmdletBinding()]",
                "param()",
                "",
                "$ErrorActionPreference = 'Stop'",
                "",
                "throw 'Retired: this entry point does not build a game executable. "
                "NativePC currently has no standalone application target; use the "
                "Windows host-validation workflow for the supported library and package tests.'",
            ],
        )
        for forbidden in (
            "default.xex",
            "XEXRecomp",
            "HULK_PC_GUEST_IMAGE",
            "xboxkrnl",
            "xam.xex",
            "rexruntime",
            "Copy-Item",
            "clang-cl",
            "cmake",
            "diligent",
        ):
            with self.subTest(forbidden=forbidden):
                self.assertNotIn(forbidden.casefold(), builder.casefold())

    def test_pc_gpu_only_cmake_branch_returns_before_original_eor_graph(self):
        cmake = CMAKE_PATH.read_text(encoding="utf-8")
        self.assertIn("option(HULK_NATIVE_EOR_PC_GPU_ONLY", cmake)
        self.assertIn(
            "HULK_NATIVE_EOR_PC_GPU_ONLY requires HULK_NATIVE_EOR_VULKAN_ONLY=ON",
            cmake,
        )
        start = cmake.index("    if(HULK_NATIVE_EOR_PC_GPU_ONLY)\n")
        end = cmake.index("    # Original EoR archives", start)
        pc_only = cmake[start:end]
        self.assertIn("hulk_add_eor_native_pc_gpu_target()", pc_only)
        self.assertIn("eor_native_pc_game_data_test", pc_only)
        self.assertIn("eor_native_pc_archive_source_test", pc_only)
        self.assertIn("eor_native_pc_texture_source_test", pc_only)
        self.assertIn("eor_native_pc_aot_shader_bank_test", pc_only)
        self.assertIn("add_test(NAME eor_native_pc_game_data_test", pc_only)
        self.assertIn("return()", pc_only)
        for forbidden in (
            "hulk_add_eor_native_resources_target()",
            "hulk_add_eor_native_gpu_target()",
            "hulk_add_original_archive_compat()",
            "eor_xdk_draw_capture.cpp",
            "eor_aot_draw_bridge.cpp",
            "xex_guest_runtime_api.cpp",
        ):
            with self.subTest(forbidden=forbidden):
                self.assertNotIn(forbidden, pc_only)

    def test_nativepc_runtime_resolves_aot_banks_from_root_or_offline_folder(self):
        game_data = (
            ROOT / "native_port" / "src" / "eor_native_pc_game_data.cpp"
        ).read_text(encoding="utf-8")
        for required in (
            'root/"eor_offline"/filename',
            'ResolveNativePcAotFile(root_,"hulk_shader_bank.bin")',
            'ResolveNativePcAotFile(root_,"HEORMAT2.bin")',
            'ResolveNativePcAotFile(root_,"HEORREF1.bin")',
            'ResolveNativePcAotFile(root_,"HEORSMP1.bin")',
        ):
            with self.subTest(required=required):
                self.assertIn(required, game_data)

    def test_pc_gpu_target_uses_only_native_host_package_sources(self):
        cmake = CMAKE_PATH.read_text(encoding="utf-8")
        start = cmake.index("function(hulk_add_eor_native_pc_gpu_target)")
        end = cmake.index("endfunction()", start)
        target = cmake[start:end]
        for source in (
            "src/eor_diligent_mesh_buffers.cpp",
            "src/eor_diligent_pc_texture.cpp",
            "src/eor_diligent_pc_dds_upload.cpp",
            "src/eor_diligent_pc_texture_residency.cpp",
            "src/eor_native_pc_game_data.cpp",
            "src/eor_diligent_spirv_shaders.cpp",
            "src/eor_native_pc_aot_shader_package.cpp",
            "src/eor_native_pc_game_runtime.cpp",
        ):
            self.assertIn(source, target)
        for required in (
            "hulk_eor_native_pc_resources",
            "hulk_native_core",
            "Diligent-GraphicsEngineVkInterface",
            "Diligent-Common",
        ):
            self.assertIn(required, target)
        # The application/runtime target must not link the source archive
        # adapter. It remains available only to offline conversion and the
        # separately linked source-research regression executables.
        self.assertNotIn("hulk_eor_native_pc_archive_source", target)
        for forbidden in (
            "eor_xdk_draw_capture.cpp",
            "eor_aot_draw_bridge.cpp",
            "eor_diligent_original_pipeline.cpp",
            "eor_xenos_texture_mips.cpp",
            "eor_guest_memory.cpp",
            "xex_guest_runtime_api.cpp",
        ):
            with self.subTest(forbidden=forbidden):
                self.assertNotIn(forbidden, target)



    def test_xexrecomp_qa_is_separate_from_zero_xbox_nativepc_job(self):
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        native = native_port_job(workflow)
        self.assertNotIn("default.xex", native)
        self.assertNotIn("XEXRecomp", native)
        self.assertIn("xexrecomp_port/**", workflow)
        self.assertLess(workflow.index("  pc2008_asi:"), workflow.index("  xexrecomp_qa:"))
        qa = workflow.split("  xexrecomp_qa:", 1)[1]
        self.assertIn("github.event_name == 'push'", qa)
        self.assertIn("github.ref == 'refs/heads/main'", qa)
        self.assertIn("TGP482/Xbox360XEXRecomp", (
            ROOT / "xexrecomp_port" / "CMakeLists.txt"
        ).read_text(encoding="utf-8"))
        for required in (
            "HULK_PRIVATE_REPO_TOKEN",
            "346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0",
            "cmake --build --preset release --target incredible_hulk incredible_hulk_code",
            "actions/upload-artifact@v4",
            "incredible_hulk.exe",
        ):
            self.assertIn(required, qa)
        self.assertIn("gh release upload hulk-ci-input-on-publish", qa)
        self.assertIn("--repo AD010/hulk-cloud", qa)
        self.assertNotIn("default.xex", qa.split("Upload compile-QA package", 1)[1])


if __name__ == "__main__":
    unittest.main(verbosity=2)
