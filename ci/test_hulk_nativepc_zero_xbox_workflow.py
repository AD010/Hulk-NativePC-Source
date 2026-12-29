#!/usr/bin/env python3
"""Enforce the no-XEX NativePC host-validation build boundary."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
WORKFLOW_PATH = ROOT / ".github" / "workflows" / "hulk-free-windows.yml"
CMAKE_PATH = ROOT / "native_port" / "CMakeLists.txt"


def native_host_job(workflow: str) -> str:
    start = workflow.index("  native_host:")
    end = workflow.index("  pc2008_asi:", start)
    return workflow[start:end]


class NativePcZeroXboxWorkflowTests(unittest.TestCase):
    def test_nativepc_job_never_downloads_or_stages_a_default_xex(self):
        workflow = native_host_job(WORKFLOW_PATH.read_text(encoding="utf-8"))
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

    def test_nativepc_job_privately_publishes_host_bundle_but_never_a_game_release(self):
        workflow = native_host_job(WORKFLOW_PATH.read_text(encoding="utf-8"))
        self.assertIn("no game EXE", workflow)
        self.assertIn("-DHULK_NATIVE_EOR_PC_GPU_ONLY=ON", workflow)
        self.assertIn("hulk_eor_win32_vulkan_host", workflow)
        self.assertIn("hulk_eor_native_pc_gpu", workflow)
        self.assertIn("eor_native_pc_game_data_test", workflow)
        self.assertIn("eor_native_pc_game_runtime_link_test", workflow)
        self.assertIn("eor_native_pc_archive_source_test", workflow)
        self.assertIn("hulk_eor_native_pc_archive_runtime", workflow)
        self.assertIn("eor_native_pc_original_arc_runtime_test", workflow)
        self.assertIn("eor_native_pc_aot_shader_bank_test", workflow)
        self.assertIn("eor_native_pc_achievement_store_test", workflow)
        self.assertIn(
            "^(eor_native_(havok_.*_test|pc_.*_test|lod_test|scene_submission_test|world_stream_test)|eor_bruce_breakable_quickdata_test)' --output-on-failure",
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
        # into the PC runtime or described as a game release.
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

        # Only the host-validation bundle is uploaded. It is not a game ZIP,
        # and GitHub Actions' public artifact service is not used.
        self.assertIn("ci/package_hulk_nativepc_host_validation.py", workflow)
        self.assertIn("Hulk-NativePC-Host-Validation-", workflow)
        self.assertIn("gh release upload hulk-ci-input-on-publish", workflow)
        self.assertIn("repos/AD010/hulk-cloud", workflow)
        self.assertIn("HULK_PRIVATE_REPO_TOKEN", workflow)
        self.assertIn("gh release download hulk-ci-input-on-publish", workflow)
        self.assertIn("--verify-archive", workflow)
        self.assertNotIn("actions/upload-artifact", workflow)
        self.assertNotIn("Hulk-NativePC-Vulkan-PresentFix", workflow)
        package_tool = (
            ROOT / "ci" / "package_hulk_nativepc_host_validation.py"
        ).read_text(encoding="utf-8")
        self.assertIn('"runtime_status": "host_validation_only"', package_tool)
        self.assertIn('"game_executable": False', package_tool)
        self.assertIn('"zero_xbox_host": True', package_tool)

    def test_direct_xexrecomp_builder_is_explicitly_qa_only(self):
        builder = (ROOT / "ci" / "build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        self.assertIn("[switch]$AllowTransitionalXexGuest", builder)
        self.assertIn("if (-not $AllowTransitionalXexGuest)", builder)
        self.assertIn("package_xexrecomp_qa.py", builder)
        self.assertNotIn("test_hulk_nativepc_direct_paths.py", builder)
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        host = native_host_job(workflow)
        self.assertNotIn("build_hulk_nativepc_direct.ps1", host)
        self.assertNotIn("default.xex", host)
        self.assertNotIn("xexrecomp_port", workflow)
        qa = workflow.split("  native_recomp_candidate:", 1)[1]
        self.assertIn("-AllowTransitionalXexGuest", qa)
        self.assertIn("HULK_PRIVATE_REPO_TOKEN", qa)
        self.assertIn("hulk-cloud", qa)
        self.assertNotIn("actions/upload-artifact", qa)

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
        self.assertIn("hulk_add_eor_native_pc_archive_runtime_target()", pc_only)
        self.assertIn("eor_native_pc_game_data_test", pc_only)
        self.assertIn("eor_native_pc_archive_source_test", pc_only)
        self.assertIn("eor_native_pc_original_arc_runtime_test", pc_only)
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

    def test_pc_gpu_target_uses_shared_native_mesh_backend_and_package_sources(self):
        cmake = CMAKE_PATH.read_text(encoding="utf-8")
        backend_start = cmake.index(
            "function(hulk_add_eor_native_mesh_upload_backend_target)"
        )
        backend_end = cmake.index("endfunction()", backend_start)
        backend = cmake[backend_start:backend_end]
        self.assertIn("add_library(hulk_eor_native_mesh_upload_backend STATIC", backend)
        self.assertIn("src/eor_diligent_mesh_buffers.cpp", backend)
        self.assertEqual(cmake.count("src/eor_diligent_mesh_buffers.cpp"), 1)

        start = cmake.index("function(hulk_add_eor_native_pc_gpu_target)")
        end = cmake.index("endfunction()", start)
        target = cmake[start:end]
        self.assertIn("hulk_add_eor_native_mesh_upload_backend_target()", target)
        self.assertIn("hulk_eor_native_mesh_upload_backend", target)
        self.assertNotIn("src/eor_diligent_mesh_buffers.cpp", target)
        for source in (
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

    def test_workflow_has_only_three_manual_product_targets(self):
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        header, jobs = workflow.split("\njobs:\n", 1)
        if "\n  push:" in workflow:
            push = workflow.split("\n  push:\n", 1)[1].split("\n  workflow_dispatch:\n", 1)[0]
            self.assertIn("branches: [main]", push)
            self.assertEqual(
                re.findall(r"^      - (.+)$", push, re.M),
                [".github/workflows/hulk-free-windows.yml"],
            )
            native_host = workflow.split("  native_host:", 1)[1].split(
                "  pc2008_asi:", 1
            )[0]
            self.assertIn(
                "github.event.head_commit.message == 'ci: validate native Havok completion chain on Windows'",
                native_host,
            )
            self.assertNotIn("head_commit.message", workflow.split("  native_recomp_candidate:", 1)[1])
            self.assertNotIn("head_commit.message", workflow.split("  pc2008_asi:", 1)[1].split("  native_recomp_candidate:", 1)[0])
        else:
            self.assertNotIn("head_commit.message", workflow)
        self.assertNotIn("\n  pull_request:", workflow)
        self.assertEqual(
            re.findall(r"^          - ([a-z_0-9]+)$", header, re.M),
            ["native_host", "pc2008_asi", "native_recomp_candidate"],
        )
        self.assertIn("default: native_host", header)
        self.assertEqual(
            re.findall(r"^  ([a-z_0-9]+): *$", jobs, re.M),
            ["native_host", "pc2008_asi", "native_recomp_candidate"],
        )
        for retired in ("xbox_nativepc", "xexrecomp_port"):
            self.assertNotIn(retired, workflow)
        candidate = workflow.split("  native_recomp_candidate:", 1)[1]
        self.assertIn("github.event_name == 'workflow_dispatch'", candidate)
        self.assertIn("inputs.target == 'native_recomp_candidate'", candidate)
        self.assertIn("ci/build_hulk_nativepc_direct.ps1", candidate)
        self.assertIn("package_xexrecomp_qa.py", candidate)
        package_tool = (ROOT / "native_port" / "recompiler" / "tools" / "package_xexrecomp_qa.py").read_text(encoding="utf-8")
        self.assertIn("xexrecomp_usa_qa_candidate", package_tool)
        self.assertNotIn("HULK_PINNED_XEX_SHA256", native_host_job(workflow))
        host = native_host_job(workflow)
        self.assertIn("inputs.target == 'native_host'", host)
        self.assertIn("cmake -S native_port -B $sourceBuild", host)
        self.assertIn("-DHULK_NATIVE_CORE_ONLY=ON", host)
        self.assertIn("eor_native_havok_heap_test", host)
        self.assertIn("eor_native_present_contract_test", host)
        self.assertIn("python native_port/recompiler/tools/test_zero_xbox_gate.py", host)
        self.assertIn("python ci/test_hulk_nativepc_source_contracts.py", host)
        self.assertIn("ctest --test-dir $sourceBuild", host)


if __name__ == "__main__":
    unittest.main(verbosity=2)
 --output-on-failure",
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
        # into the PC runtime or described as a game release.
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

        # Only the host-validation bundle is uploaded. It is not a game ZIP,
        # and GitHub Actions' public artifact service is not used.
        self.assertIn("ci/package_hulk_nativepc_host_validation.py", workflow)
        self.assertIn("Hulk-NativePC-Host-Validation-", workflow)
        self.assertIn("gh release upload hulk-ci-input-on-publish", workflow)
        self.assertIn("repos/AD010/hulk-cloud", workflow)
        self.assertIn("HULK_PRIVATE_REPO_TOKEN", workflow)
        self.assertIn("gh release download hulk-ci-input-on-publish", workflow)
        self.assertIn("--verify-archive", workflow)
        self.assertNotIn("actions/upload-artifact", workflow)
        self.assertNotIn("Hulk-NativePC-Vulkan-PresentFix", workflow)
        package_tool = (
            ROOT / "ci" / "package_hulk_nativepc_host_validation.py"
        ).read_text(encoding="utf-8")
        self.assertIn('"runtime_status": "host_validation_only"', package_tool)
        self.assertIn('"game_executable": False', package_tool)
        self.assertIn('"zero_xbox_host": True', package_tool)

    def test_direct_xexrecomp_builder_is_explicitly_qa_only(self):
        builder = (ROOT / "ci" / "build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        self.assertIn("[switch]$AllowTransitionalXexGuest", builder)
        self.assertIn("if (-not $AllowTransitionalXexGuest)", builder)
        self.assertIn("package_xexrecomp_qa.py", builder)
        self.assertNotIn("test_hulk_nativepc_direct_paths.py", builder)
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        host = native_host_job(workflow)
        self.assertNotIn("build_hulk_nativepc_direct.ps1", host)
        self.assertNotIn("default.xex", host)
        self.assertNotIn("xexrecomp_port", workflow)
        qa = workflow.split("  native_recomp_candidate:", 1)[1]
        self.assertIn("-AllowTransitionalXexGuest", qa)
        self.assertIn("HULK_PRIVATE_REPO_TOKEN", qa)
        self.assertIn("hulk-cloud", qa)
        self.assertNotIn("actions/upload-artifact", qa)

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
        self.assertIn("hulk_add_eor_native_pc_archive_runtime_target()", pc_only)
        self.assertIn("eor_native_pc_game_data_test", pc_only)
        self.assertIn("eor_native_pc_archive_source_test", pc_only)
        self.assertIn("eor_native_pc_original_arc_runtime_test", pc_only)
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

    def test_pc_gpu_target_uses_shared_native_mesh_backend_and_package_sources(self):
        cmake = CMAKE_PATH.read_text(encoding="utf-8")
        backend_start = cmake.index(
            "function(hulk_add_eor_native_mesh_upload_backend_target)"
        )
        backend_end = cmake.index("endfunction()", backend_start)
        backend = cmake[backend_start:backend_end]
        self.assertIn("add_library(hulk_eor_native_mesh_upload_backend STATIC", backend)
        self.assertIn("src/eor_diligent_mesh_buffers.cpp", backend)
        self.assertEqual(cmake.count("src/eor_diligent_mesh_buffers.cpp"), 1)

        start = cmake.index("function(hulk_add_eor_native_pc_gpu_target)")
        end = cmake.index("endfunction()", start)
        target = cmake[start:end]
        self.assertIn("hulk_add_eor_native_mesh_upload_backend_target()", target)
        self.assertIn("hulk_eor_native_mesh_upload_backend", target)
        self.assertNotIn("src/eor_diligent_mesh_buffers.cpp", target)
        for source in (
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

    def test_workflow_has_only_three_manual_product_targets(self):
        workflow = WORKFLOW_PATH.read_text(encoding="utf-8")
        header, jobs = workflow.split("\njobs:\n", 1)
        if "\n  push:" in workflow:
            push = workflow.split("\n  push:\n", 1)[1].split("\n  workflow_dispatch:\n", 1)[0]
            self.assertIn("branches: [main]", push)
            self.assertEqual(
                re.findall(r"^      - (.+)$", push, re.M),
                [".github/workflows/hulk-free-windows.yml"],
            )
            native_host = workflow.split("  native_host:", 1)[1].split(
                "  pc2008_asi:", 1
            )[0]
            self.assertIn(
                "github.event.head_commit.message == 'ci: validate native Havok completion chain on Windows'",
                native_host,
            )
            self.assertNotIn("head_commit.message", workflow.split("  native_recomp_candidate:", 1)[1])
            self.assertNotIn("head_commit.message", workflow.split("  pc2008_asi:", 1)[1].split("  native_recomp_candidate:", 1)[0])
        else:
            self.assertNotIn("head_commit.message", workflow)
        self.assertNotIn("\n  pull_request:", workflow)
        self.assertEqual(
            re.findall(r"^          - ([a-z_0-9]+)$", header, re.M),
            ["native_host", "pc2008_asi", "native_recomp_candidate"],
        )
        self.assertIn("default: native_host", header)
        self.assertEqual(
            re.findall(r"^  ([a-z_0-9]+): *$", jobs, re.M),
            ["native_host", "pc2008_asi", "native_recomp_candidate"],
        )
        for retired in ("xbox_nativepc", "xexrecomp_port"):
            self.assertNotIn(retired, workflow)
        candidate = workflow.split("  native_recomp_candidate:", 1)[1]
        self.assertIn("github.event_name == 'workflow_dispatch'", candidate)
        self.assertIn("inputs.target == 'native_recomp_candidate'", candidate)
        self.assertIn("ci/build_hulk_nativepc_direct.ps1", candidate)
        self.assertIn("package_xexrecomp_qa.py", candidate)
        package_tool = (ROOT / "native_port" / "recompiler" / "tools" / "package_xexrecomp_qa.py").read_text(encoding="utf-8")
        self.assertIn("xexrecomp_usa_qa_candidate", package_tool)
        self.assertNotIn("HULK_PINNED_XEX_SHA256", native_host_job(workflow))
        host = native_host_job(workflow)
        self.assertIn("inputs.target == 'native_host'", host)
        self.assertIn("cmake -S native_port -B $sourceBuild", host)
        self.assertIn("-DHULK_NATIVE_CORE_ONLY=ON", host)
        self.assertIn("eor_native_havok_heap_test", host)
        self.assertIn("eor_native_present_contract_test", host)
        self.assertIn("python native_port/recompiler/tools/test_zero_xbox_gate.py", host)
        self.assertIn("python ci/test_hulk_nativepc_source_contracts.py", host)
        self.assertIn("ctest --test-dir $sourceBuild", host)


if __name__ == "__main__":
    unittest.main(verbosity=2)
