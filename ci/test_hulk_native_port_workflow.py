#!/usr/bin/env python3
"""Guard the unified standalone NativePC Actions build."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
WORKFLOW = ROOT / ".github" / "workflows" / "hulk-free-windows.yml"


class NativePortWorkflowTests(unittest.TestCase):
    def test_windows_preflight_compiles_offline_nativepc_asset_exporters(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        for target in (
            "hulk_export_native_models",
            "hulk_export_native_textures",
            "eor_native_pc_package_test",
            "eor_native_pc_texture_package_test",
            "eor_native_dds_export_test",
            "eor_original_texture_packed_uncompressed_test",
        ):
            self.assertIn(target, workflow)
        self.assertIn("ctest --test-dir $nativeResourceBuild -C Release --output-on-failure", workflow)

    def test_nativepc_release_does_not_restore_or_bundle_xbox_game_data(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        self.assertNotIn("Download and verify prior private USA game data", workflow)
        self.assertNotIn("ci/extract_verified_hulk_game_data.py", workflow)
        self.assertNotIn("$sourcePatterns = @(", workflow)
        self.assertNotIn("$legacyDataSeeds = @(", workflow)
        self.assertIn("# No Xbox Data/ARC/IND extraction or packaging occurs in this build.", workflow)
        # This still marks a compiler input; the installed ZIP itself has no XEX.
        self.assertIn("Download and authenticate original USA XEX", workflow)
        self.assertIn("HULK_PINNED_XEX_SHA256", workflow)

    def test_private_cache_candidates_are_verified_one_at_a_time(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("param([object[]]$Assets,[string]$Destination)", workflow)
        self.assertIn("foreach ($candidate in $Assets)", workflow)
        self.assertIn("$expectedDigest = [string]$candidate.Digest", workflow)
        self.assertIn("Move-Item -LiteralPath $partial -Destination $Destination -Force", workflow)
        self.assertIn("$compilerAsset = Receive-VerifiedPrivateAsset -Assets $compilerAsset", workflow)
        self.assertIn("$codegenAsset = Receive-VerifiedPrivateAsset -Assets $codegenAsset", workflow)
        self.assertNotIn("Receive-VerifiedPrivateAsset $compilerAsset $compilerArchive", workflow)

    def test_nativepc_package_graph_excludes_xdk_capture_and_xenos_decoders(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        start = cmake.index("function(hulk_add_eor_native_pc_resources_target)")
        end = cmake.index("endfunction()", start)
        pc_resources = cmake[start:end]
        for source in (
            "src/eor_model_resource.cpp",
            "src/eor_model_surfaces.cpp",
            "src/eor_native_mesh_geometry.cpp",
            "src/eor_native_attributes.cpp",
            "src/eor_native_mesh_upload.cpp",
            "src/eor_original_model_upload.cpp",
            "src/eor_native_world_stream.cpp",
            "src/eor_native_pc_package.cpp",
            "src/eor_native_pc_texture_package.cpp",
        ):
            self.assertIn(source, pc_resources)
        for legacy_source in (
            "eor_xdk_draw_capture.cpp",
            "eor_xenos_texture_mips.cpp",
            "eor_aot_draw_bridge.cpp",
            "eor_source_mip_resolver.cpp",
        ):
            self.assertNotIn(legacy_source, pc_resources)

        gpu_start = cmake.index("function(hulk_add_eor_native_pc_gpu_target)")
        gpu_end = cmake.index("endfunction()", gpu_start)
        pc_gpu = cmake[gpu_start:gpu_end]
        self.assertIn("hulk_eor_native_pc_resources", pc_gpu)
        self.assertNotIn("hulk_eor_native_resources", pc_gpu)

        legacy_start = cmake.index("function(hulk_add_eor_native_resources_target)")
        legacy_end = cmake.index("endfunction()", legacy_start)
        legacy = cmake[legacy_start:legacy_end]
        self.assertIn("hulk_add_eor_native_pc_resources_target()", legacy)
        self.assertIn("hulk_eor_native_pc_resources", legacy)

    def test_nativepc_texture_package_bgra_fixture_declares_linear_pitch(self):
        texture_test = (
            ROOT / "ci/eor_native_pc_texture_package_test.cpp"
        ).read_text(encoding="utf-8")
        dds = texture_test.split("std::vector<std::byte> Dds()", 1)[1].split("return b;", 1)[0]
        self.assertIn("Patch32(b,8,0x100f)", dds)

    def test_nativepc_texture_package_r8_fixture_declares_one_mip(self):
        texture_test = (
            ROOT / "ci/eor_native_pc_texture_package_test.cpp"
        ).read_text(encoding="utf-8")
        r8 = texture_test.split("const auto r8=DecodeNativePcDds", 1)[1].split("return b;", 1)[0]
        self.assertIn("set(28,1)", r8)

    def test_nativepc_model_export_releases_source_bytes_and_accounts_non_geometry(self):
        exporter = (ROOT / "ci/eor_export_native_models.cpp").read_text(encoding="utf-8")
        self.assertIn("native->model.bytes.clear();", exporter)
        self.assertIn("native->model.bytes.shrink_to_fit();", exporter)
        self.assertIn("native->decoded_meshes.empty()", exporter)
        self.assertIn("no_indexed_geometry", exporter)
        self.assertIn("WritePackage(temporary,geometry_hashes", exporter)
        self.assertNotIn("WritePackage(temporary,hashes", exporter)

    def test_nativepc_texture_package_test_imports_the_shared_crc_namespace(self):
        texture_test = (
            ROOT / "ci/eor_native_pc_texture_package_test.cpp"
        ).read_text(encoding="utf-8")
        self.assertIn("using hulk::eor::BufferCrc32;", texture_test)

    def test_nativepc_offline_export_does_not_build_the_legacy_renderer(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        conversion_start = cmake.index(
            "function(hulk_add_eor_native_asset_conversion_target)"
        )
        conversion_end = cmake.index("endfunction()", conversion_start)
        conversion = cmake[conversion_start:conversion_end]
        for source in (
            "src/eor_archive.cpp",
            "src/eor_usa_index.cpp",
            "src/eor_original_model_assets.cpp",
            "src/eor_original_texture_assets.cpp",
            "src/eor_original_texture_archive_streams.cpp",
            "src/eor_original_texture_streams.cpp",
            "src/eor_original_texture_mip_ranges.cpp",
            "src/eor_original_texture_gpu_layout.cpp",
            "src/eor_xenos_texture_mips.cpp",
        ):
            self.assertIn(source, conversion)
        for renderer_source in (
            "eor_xdk_draw_capture.cpp",
            "eor_aot_draw_bridge.cpp",
            "eor_spirv_bank.cpp",
            "eor_native_frame.cpp",
            "eor_original_model_upload.cpp",
        ):
            self.assertNotIn(renderer_source, conversion)

        export_start = cmake.index("if(HULK_NATIVE_RESOURCE_EXPORT_ONLY)")
        export_end = cmake.index("option(HULK_NATIVE_CORE_ONLY", export_start)
        export_mode = cmake[export_start:export_end]
        self.assertIn("hulk_add_eor_native_asset_conversion_target()", export_mode)
        self.assertNotIn("hulk_add_eor_native_resources_target()", export_mode)
        self.assertNotIn("hulk_add_original_archive_compat()", export_mode)
        self.assertIn("hulk_eor_native_asset_conversion", export_mode)
        self.assertIn("hulk_eor_native_pc_resources", export_mode)

    def test_diligent_serial_failure_replays_exact_compile_commands_without_sccache(self):
        builder = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        self.assertIn("ci/test_replay_diligent_compile.py", builder)
        self.assertIn("ci/replay_diligent_compile.py", builder)
        serial = builder.index("--parallel','1')")
        replay = builder.index("ci/replay_diligent_compile.py", serial)
        self.assertLess(serial, replay)
        self.assertIn("without sccache", builder)
        self.assertIn("Direct clang-cl replay succeeded", builder)

    def test_diligent_subtree_is_created_without_sccache_launcher(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        policy = cmake.split(
            "function(hulk_configure_diligent_cpu_isa)", 1
        )[1].split("endfunction()", 1)[0]
        self.assertIn("get_target_property(_hulk_accessories_launcher", policy)
        self.assertIn("compiler launcher disabled", policy)
        self.assertIn("foreach(_target IN ITEMS", policy)
        for target in (
            "Diligent-GraphicsAccessories",
            "Diligent-Common",
            "Diligent-GraphicsEngineVk-static",
            "SPIRV-Tools-static",
            "SPIRV-Tools-opt",
            "spirv-cross-core",
            "spirv-cross-glsl",
            "Diligent-ShaderTools",
        ):
            self.assertIn(target, policy)
        self.assertIn("foreach(_language IN ITEMS C CXX)", policy)
        self.assertNotIn("set_property(TARGET Diligent-GraphicsAccessories", policy)
        standalone = cmake.split("if(HULK_NATIVE_EOR_VULKAN_ONLY)", 1)[1].split(
            "if(HULK_NATIVE_CORE_ONLY)", 1
        )[0]
        add = standalone.index('add_subdirectory("${_hulk_diligent_source}"')
        clear_c = standalone.rfind('set(CMAKE_C_COMPILER_LAUNCHER "")', 0, add)
        clear_cxx = standalone.rfind('set(CMAKE_CXX_COMPILER_LAUNCHER "")', 0, add)
        restore_c = standalone.index(
            'set(CMAKE_C_COMPILER_LAUNCHER "${_hulk_parent_c_launcher}")', add
        )
        restore_cxx = standalone.index(
            'set(CMAKE_CXX_COMPILER_LAUNCHER "${_hulk_parent_cxx_launcher}")', add
        )
        self.assertGreater(clear_c, 0)
        self.assertGreater(clear_cxx, clear_c)
        self.assertGreater(restore_c, add)
        self.assertGreater(restore_cxx, add)
        self.assertLess(add, restore_c)
        self.assertLess(add, restore_cxx)
        self.assertIn('set(CMAKE_CXX_COMPILER_LAUNCHER "" CACHE STRING "DiligentCore direct compiler" FORCE)', standalone)
        self.assertIn('set(CMAKE_CXX_COMPILER_LAUNCHER "${_hulk_parent_cxx_launcher}" CACHE STRING "NativePC compiler launcher" FORCE)', standalone)
        self.assertIn("hulk_disable_compiler_launchers_in_subtree(", standalone)
        self.assertIn("--audit-launcher-only", (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8"))

    def test_diligent_pixel_target_retries_serially_after_parallel_failure(self):
        builder = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        target = "hulk_cloud_vulkan_pixel_test"
        first = builder.index("Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','hulk_cloud_vulkan_pixel_test','--parallel','2')")
        retry = builder.index("Invoke-Checked 'cmake' @('--build',$BuildDir,'--target','hulk_cloud_vulkan_pixel_test','--parallel','1')", first)
        self.assertLess(first, retry)
        self.assertIn("retrying the same target with one compiler process", builder)
        self.assertIn("Serial Vulkan pixel-test compile retry succeeded.", builder)

    def test_legacy_xex_guest_builder_is_permanently_disabled(self):
        builder = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        self.assertTrue(builder.startswith("[CmdletBinding()]\\nparam()\\n"))
        self.assertNotIn("AllowTransitionalXexGuest", builder)
        disabled = builder.index("throw 'Disabled: the legacy builder")
        first_build_function = builder.index("function Invoke-Checked")
        self.assertLess(disabled, first_build_function)

    def test_direct_guest_build_is_staged_before_final_host_link(self):
        builder = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        phases = (
            "'--target','hulk_xex_abi_tests'",
            "'ctest' @('--test-dir',$BuildDir,'-R','^hulk_xex_','--output-on-failure')",
            "'--target','hulk_xex_scan'",
            "'--target','xex_recomp'",
            "'--target','recompile_incredible_hulk'",
            "'--target','incredible_hulk'",
        )
        positions = [builder.index(phase) for phase in phases]
        self.assertEqual(positions, sorted(positions))
        self.assertIn("The USA scanner must finish before PPC recompilation.", builder)
        self.assertIn("Generated USA code must exist before the host link starts.", builder)
        self.assertLess(positions[-2], builder.index("test_hulk_indirect_dispatch_codegen.py"))
        self.assertLess(builder.index("test_hulk_indirect_dispatch_codegen.py"), positions[-1])

    def test_incremental_compiler_cache_is_persisted_after_failed_builds(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        step_start = workflow.index("- name: Persist changed private NativePC incremental caches")
        step_end = workflow.index("- name: Verify source-free direct NativePC runtime ZIP", step_start)
        persist_step = workflow[step_start:step_end]
        self.assertIn("if: always() && !cancelled()", persist_step)
        self.assertIn("steps.restore_private_cache.outcome == 'success'", persist_step)
        self.assertIn("steps.restore_private_cache.outputs.restored == 'true'", persist_step)
        self.assertNotIn("steps.build_application.outcome == 'success'", persist_step)

    def test_renderer_window_registration_has_matching_rollback(self):
        window = (ROOT / "native_port/src/launcher/game_window.cpp").read_text(encoding="utf-8")
        startup = (ROOT / "native_port/src/eor_win32_startup.cpp").read_text(encoding="utf-8")
        self.assertIn("void GameWindowUnregisterNativeWindow(void* handle) noexcept", window)
        self.assertIn("compare_exchange_strong(expected,nullptr", window)
        self.assertIn("std::function<void(void*)> unregister_window", (ROOT / "native_port/src/eor_native_startup.h").read_text())
        self.assertIn("services.unregister_window(hwnd)", startup)
        self.assertIn("GameWindowUnregisterNativeWindow(handle)", (ROOT / "native_port/src/main.cpp").read_text())

    def test_eor_native_startup_and_rex_free_guest_memory_run_in_windows_preflight(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("ci/eor_native_startup_test.cpp", text)
        self.assertIn("native_port/src/eor_win32_startup.cpp", text)
        self.assertIn("-DHULK_EOR_ONLY=1", text)
        self.assertIn("[HULK/EOR-STARTUP] Actual StartNativeEorHost transaction order", text)
        self.assertIn("ci/eor_native_guest_memory_test.cpp", text)
        self.assertIn("native_port/src/eor_guest_memory.cpp", text)
        self.assertIn("[HULK/EOR-GUEST-MEMORY] split mapping", text)

    def test_native_port_build_is_not_cancelled_and_parallelism_is_bounded(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        build = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        self.assertIn("cancel-in-progress: false", workflow)
        self.assertNotIn("cancel-in-progress: true", workflow)
        parallel_targets = {
            "hulk_cloud_vulkan_pixel_test": 2,
            "hulk_xex_abi_tests": 2,
            "hulk_xex_scan": 2,
            "xex_recomp": 2,
            "recompile_incredible_hulk": 2,
            "incredible_hulk": 2,
        }
        for target, workers in parallel_targets.items():
            command = f"'--build',$BuildDir,'--target','{target}','--parallel','{workers}'"
            self.assertIn(command, build)
        self.assertNotIn("native_port/BUILD_WINDOWS.ps1 -GameRoot $gameRoot -EorNative", workflow)

    def test_direct_nativepc_uses_clangcl_and_one_product_executable(self):
        build = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        cmake = (ROOT / "native_port/recompiler/CMakeLists.txt").read_text(encoding="utf-8")
        preset = (ROOT / "native_port/recompiler/CMakePresets.json").read_text(encoding="utf-8")
        self.assertIn("'-G','Ninja'", build)
        self.assertIn("'-DCMAKE_C_COMPILER=clang-cl'", build)
        self.assertIn("'-DCMAKE_CXX_COMPILER=clang-cl'", build)
        self.assertIn("'-DHULK_XEX_BUILD_RUNTIME=ON'", build)
        self.assertIn("'-DHULK_XEX_BUILD_CERTIFIED=OFF'", build)
        self.assertIn('"CMAKE_CXX_COMPILER": "clang-cl"', preset)
        self.assertIn("project(incredible_hulk LANGUAGES C CXX)", cmake)
        self.assertIn("add_xex_image(incredible_hulk default.xex game.toml", cmake)
        self.assertNotIn("HulkXexNative", cmake)
        self.assertIn("if (Test-Path -LiteralPath (Join-Path $BuildDir 'HulkXexNative.exe'))", build)

    def test_transitional_rex_native_port_target_requires_explicit_developer_opt_in(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        builder = (ROOT / "native_port/BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        workflow = WORKFLOW.read_text(encoding="utf-8")
        direct = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        self.assertIn('option(HULK_ENABLE_TRANSITIONAL_REX_RUNTIME', cmake)
        option_block = cmake.split('option(HULK_ENABLE_TRANSITIONAL_REX_RUNTIME', 1)[1].split('if(NOT HULK_ENABLE_TRANSITIONAL_REX_RUNTIME)', 1)[0]
        self.assertIn('"Allow the legacy ReXGlue executable for explicit developer QA only; never a NativePC release"', option_block)
        self.assertRegex(option_block, r'\bOFF\s*\)')
        self.assertIn('if(NOT HULK_ENABLE_TRANSITIONAL_REX_RUNTIME)', cmake)
        guard = cmake.split('# Temporary generated-code and host compatibility integration.', 1)[0]
        self.assertIn('message(FATAL_ERROR', guard)
        self.assertIn('HULK_ENABLE_TRANSITIONAL_REX_RUNTIME=ON', builder)
        self.assertIn('[switch]$AllowTransitionalReXRuntime', builder)
        self.assertIn('if (-not $AllowTransitionalReXRuntime)', builder)
        self.assertIn('ci/build_hulk_nativepc_direct.ps1', workflow)
        self.assertNotIn('HULK_ENABLE_TRANSITIONAL_REX_RUNTIME', direct)
        self.assertNotIn('native_port/BUILD_WINDOWS.ps1 -GameRoot $gameRoot -EorNative', workflow)

    def test_existing_nativepc_application_is_the_only_primary_game_target(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:", text)
        self.assertNotIn("xexrecomp_port", text)
        self.assertIn("native_port/recompiler/**", text)
        self.assertIn("default: native_port", text)
        self.assertIn("- native_port", text)
        self.assertIn("inputs.target == 'native_port'", text)
        self.assertNotIn("xbox_nativepc", text)
        self.assertNotIn("Hulk NativePC - standalone USA XEXRecomp", text)
        self.assertNotIn("\n  build:", text)
        native = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        build = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        self.assertIn("ci/build_hulk_nativepc_direct.ps1", native)
        self.assertIn("incredible_hulk.exe", build)
        self.assertNotIn("native_port/BUILD_WINDOWS.ps1 -GameRoot $gameRoot -EorNative", native)

    def test_native_port_actions_expressions_are_not_escaped(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertNotIn(chr(92) + chr(36) + chr(123) * 2, text)
        self.assertIn(chr(36) + chr(123) * 2 + " secrets.HULK_PRIVATE_REPO_TOKEN }}", text)

    def test_existing_application_builder_is_invoked(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("ci/build_hulk_nativepc_direct.ps1", text)
        self.assertNotIn("native_port/BUILD_WINDOWS.ps1 -GameRoot $gameRoot -EorNative", text)
        self.assertNotIn("-EorNative -Avx2", text)
        self.assertIn("Hulk-NativePC-Vulkan-PresentFix-$shortSha.zip", text)
        job = text.split("  native_port:", 1)[1].split("\\n  pc2008_asi:", 1)[0]
        self.assertNotIn("HulkXexNative.exe", job)

    def test_native_host_exception_handling_is_limited_to_required_translation_units(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        native_core = cmake.split("add_library(hulk_native_core STATIC", 1)[1].split(")", 1)[0]
        self.assertNotIn("src/eor_guest_memory.cpp", native_core)
        self.assertNotIn("src/eor_xex_runtime_mode.cpp", native_core)
        adapter = cmake.split("add_library(hulk_xex_compat_core STATIC", 1)[1].split(")", 1)[0]
        self.assertIn("src/eor_guest_memory.cpp", adapter)
        self.assertIn("src/eor_xex_runtime_mode.cpp", adapter)
        self.assertIn("src/native_game_data_root_store.cpp", native_core)
        for console_audio_source in (
            "src/eor_fmod_project.cpp", "src/eor_fmod_catalog.cpp",
            "src/eor_native_audio_xaudio2.cpp", "src/eor_fsb3_xma.cpp",
            "src/eor_fsb3_xma_stub.cpp"):
            self.assertNotIn(console_audio_source, native_core)
        self.assertIn("src/assets_locator.cpp", native_core)
        self.assertIn("function(hulk_enable_native_host_exceptions target)", cmake)
        for target in (
            "hulk_native_core",
            "hulk_eor_native_resources",
            "hulk_eor_native_gpu",
            "hulk_eor_win32_vulkan_host",
        ):
            self.assertIn(f"hulk_enable_native_host_exceptions({target})", cmake)
        self.assertIn("target_compile_options(${target} PRIVATE /EHsc)", cmake)
        self.assertIn("target_compile_options(${target} PRIVATE -fexceptions)", cmake)
        self.assertNotIn("hulk_enable_native_host_exceptions(incredible_hulk)", cmake)
        self.assertIn("src/eor_native_pcm_audio_xaudio2.cpp", cmake)
        self.assertIn("target_link_libraries(hulk_native_core PUBLIC shell32 ole32 comdlg32 bcrypt xaudio2)", cmake)
        pcm_header = (ROOT / "native_port/src/eor_native_pcm_audio_xaudio2.h").read_text(encoding="utf-8")
        pcm_source = (ROOT / "native_port/src/eor_native_pcm_audio_xaudio2.cpp").read_text(encoding="utf-8")
        self.assertIn("ValidNativePcm16", pcm_header)
        self.assertIn("NativePcmXAudio2Output", pcm_header)
        for forbidden in ("eor_fmod_project.h", "eor_fsb3", "eor_archive.h", "rex/"):
            self.assertNotIn(forbidden, pcm_header + pcm_source)
        test_source = (ROOT / "ci/eor_native_audio_pcm_test.cpp").read_text(encoding="utf-8")
        self.assertIn("eor_native_pcm_audio_xaudio2.h", test_source)
        self.assertNotIn("eor_native_audio_xaudio2.h", test_source)
        self.assertNotIn("eor_native_audio_route.h", test_source)

    def test_native_pc_game_data_catalog_is_optional_preconverted_cache(self):
        header = (ROOT / "native_port/src/eor_native_pc_game_data.h").read_text(encoding="utf-8")
        source = (ROOT / "native_port/src/eor_native_pc_game_data.cpp").read_text(encoding="utf-8")
        for text in (header, source):
            self.assertNotIn("eor_archive.h", text)
            self.assertNotIn("OriginalXboxTextureAssets", text)
            self.assertNotIn("OriginalModelAssets", text)
        self.assertIn("Optional preconverted host-cache catalog", header)
        self.assertIn("NOT the canonical installed asset format", header)
        self.assertIn('root_/"models.hpk"', source)
        self.assertIn('root_/"textures.hpk"', source)
        self.assertIn("TakeModelSource()", header)
        self.assertIn("CreateWorldStream(", header)
        self.assertIn("std::make_unique<NativeWorldStream>", source)
        self.assertIn("InitializeTextureResidency", header)
        self.assertIn("DiligentNativePcTextureResidency", header)

    def test_original_ind_arc_is_the_default_native_game_data_provider(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        gpu = cmake.split("function(hulk_add_eor_native_gpu_target)", 1)[1].split("endfunction()", 1)[0]
        for required in (
            "hulk_add_eor_native_resources_target()",
            "hulk_add_original_archive_compat()",
            "src/eor_diligent_xenos_textures.cpp",
            "src/eor_diligent_original_texture_residency.cpp",
            "src/eor_native_archive_game_data.cpp",
            "hulk_original_archive_compat",
        ):
            self.assertIn(required, gpu)
        for forbidden in (
            "hulk_eor_native_pc_gpu",
            "hulk_add_eor_native_pc_gpu_target()",
            "eor_diligent_pc_eor_residency.cpp",
            "models.hpk",
            "textures.hpk",
        ):
            self.assertNotIn(forbidden, gpu)
        self.assertNotIn(
            "target_link_libraries(incredible_hulk PRIVATE hulk_eor_native_pc_gpu)",
            cmake,
        )

        catalog_header = (ROOT / "native_port/src/eor_native_archive_game_data.h").read_text(encoding="utf-8")
        catalog = (ROOT / "native_port/src/eor_native_archive_game_data.cpp").read_text(encoding="utf-8")
        self.assertIn("class NativeOriginalArcGameDataCatalog final", catalog_header)
        for token in (
            "source::FindGraphicsArchives(root_)",
            "Index::LoadPinnedUsaGraphicsArchive(found->index)",
            "models->second.size()!=4174u",
            "textures->second.size()!=6669u",
            "streams->second.size()!=5836u",
            "ArchiveCoversIndexedGroup(models->second,found->models)",
            "ArchiveCoversIndexedGroup(textures->second,found->textures)",
            "ArchiveCoversIndexedGroup(streams->second,found->streams)",
            "OriginalXboxTextureAssets::OpenPinnedUsa",
            "std::make_unique<ArchiveModelSource>",
            "std::make_unique<gpu::DiligentOriginalTextureResidency>",
        ):
            self.assertIn(token, catalog)

        bridge = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
        for token in (
            "source::GraphicsArchivePaths original_archives",
            "textures::OriginalXboxTextureAssets original_texture_assets",
            "gpu::DiligentOriginalTextureResidency textures",
            "OriginalXboxTextureAssets::OpenPinnedUsa",
            "candidates->LoadFromOriginalXboxArchive",
            "std::make_unique<world::ArchiveModelSource>",
        ):
            self.assertIn(token, bridge)
        for forbidden in (
            "NativePcPackageModelSource",
            "NativePcTexturePackage",
            "DiligentNativePcEorTextureResidency",
            "models.hpk",
            "textures.hpk",
            "InstallNativePcPackageRoot",
            "g_native_pc_package_root",
        ):
            self.assertNotIn(forbidden, bridge)

        startup = (ROOT / "native_port/recompiler/src/common/hulk_native_eor_host.cpp").read_text(encoding="utf-8")
        self.assertNotIn("InstallNativePcPackageRoot", startup)
        self.assertNotIn("models.hpk", startup)
        self.assertNotIn("textures.hpk", startup)
        self.assertIn("FindGraphicsArchives", startup)

    def test_native_pc_gpu_target_excludes_xbox_texture_runtime(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        target = cmake.split("function(hulk_add_eor_native_pc_gpu_target)", 1)[1].split("endfunction()", 1)[0]
        for forbidden in ("eor_diligent_xenos_textures.cpp", "eor_diligent_material_textures.cpp",
                          "eor_diligent_texture_residency.cpp", "hulk_eor_native_gpu",
                          "hulk_original_archive_compat", "eor_diligent_texture.cpp"):
            self.assertNotIn(forbidden, target)
        for required in ("eor_diligent_pc_texture.cpp", "eor_diligent_pc_dds_upload.cpp",
                         "eor_diligent_pc_texture_residency.cpp", "eor_native_pc_game_data.cpp"):
            self.assertIn(required, target)
        for path in ("eor_diligent_pc_texture.h", "eor_diligent_pc_dds_upload.h",
                     "eor_diligent_pc_texture_residency.h", "eor_native_pc_game_data.h"):
            source = (ROOT / "native_port/src" / path).read_text(encoding="utf-8")
            self.assertNotIn("guest_object", source)
            source_without_comments = re.sub(r"//[^\n]*|/\*[\s\S]*?\*/", "", source)
            self.assertNotIn("xdk", source_without_comments.lower())
            self.assertNotIn("eor_diligent_texture.h", source)

    def test_native_pc_texture_package_is_archive_free_and_complete(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        reader = (ROOT / "native_port/src/eor_native_pc_texture_package.cpp").read_text(encoding="utf-8")
        header = (ROOT / "native_port/src/eor_native_pc_texture_package.h").read_text(encoding="utf-8")
        exporter = (ROOT / "ci/eor_export_native_textures.cpp").read_text(encoding="utf-8")
        dds = (ROOT / "native_port/src/eor_native_dds_export.h").read_text(encoding="utf-8")
        self.assertIn("src/eor_native_pc_texture_package.cpp", cmake)
        self.assertIn("class NativePcTexturePackage final", header)
        self.assertIn("BufferCrc32(directory)", reader)
        self.assertIn("BufferCrc32(payload)", reader)
        self.assertNotIn("ReadResource(", reader)
        self.assertNotIn("Index::Load", reader)
        self.assertIn('"HULKTPK1"', exporter)
        self.assertIn("No incomplete textures.hpk retained", exporter)
        self.assertIn("eor_native_pc_texture_package_test", cmake)
        self.assertNotIn("expand==1", dds)
        self.assertIn("Native PC DDS base pitch/linear size mismatch", reader)
        self.assertIn("DecodeNativePcDds(image.hash,bytes)", exporter)
        self.assertIn("layout.block==4u", reader)

    def test_native_pc_model_package_is_a_host_only_runtime_source(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        resources = cmake.split("function(hulk_add_eor_native_pc_resources_target)", 1)[1].split("endfunction()", 1)[0]
        package = (ROOT / "native_port/src/eor_native_pc_package.cpp").read_text(encoding="utf-8")
        package_header = (ROOT / "native_port/src/eor_native_pc_package.h").read_text(encoding="utf-8")
        uploader = (ROOT / "native_port/src/eor_native_mesh_upload.cpp").read_text(encoding="utf-8")
        converter = (ROOT / "ci/eor_export_native_models.cpp").read_text(encoding="utf-8")
        self.assertIn("src/eor_native_pc_package.cpp", resources)
        self.assertIn("class NativePcPackageModelSource final : public ModelSource", package_header)
        self.assertIn("BufferCrc32(directory)", package)
        self.assertIn("BufferCrc32(payload)", package)
        self.assertNotIn("ReadResource(", package)
        self.assertNotIn("Index::Load", package)
        for path in ("eor_native_model_types.h", "eor_original_model_upload.h",
                     "eor_native_world_stream.h", "eor_native_pc_package.h",
                     "eor_diligent_texture.h", "eor_diligent_pc_dds_upload.h",
                     "eor_diligent_pc_texture_residency.h"):
            self.assertNotIn("eor_archive.h", (ROOT / "native_port/src" / path).read_text(encoding="utf-8"))
        self.assertNotIn("eor_original_texture_assets.h",
                         (ROOT / "native_port/src/eor_diligent_pc_texture_residency.h").read_text(encoding="utf-8"))
        self.assertIn("native_pc_package_payload", uploader)
        self.assertIn("DecodeOriginalXboxArchiveAttribute", converter)
        self.assertIn("original_vertex_stream.clear()", converter)
        self.assertIn("original_attribute_declarations.clear()", converter)
        self.assertIn("add_executable(hulk_export_native_models ../ci/eor_export_native_models.cpp)", cmake)
        exporter_target = cmake.split("add_executable(hulk_export_native_models", 1)[1].split("target_compile_definitions", 1)[0]
        self.assertIn("target_link_libraries(hulk_export_native_models PRIVATE", exporter_target)
        self.assertIn("hulk_eor_native_asset_conversion", exporter_target)
        package_test = cmake.split("add_executable(eor_native_pc_package_test", 1)[1].split("add_test(NAME eor_native_pc_package_test", 1)[0]
        self.assertIn("target_link_libraries(eor_native_pc_package_test PRIVATE", package_test)
        self.assertIn("hulk_eor_native_pc_resources", package_test)
        testing_block = cmake.split("if(HULK_NATIVE_RESOURCE_EXPORT_ONLY)", 1)[1].split("return()", 1)[0]
        self.assertLess(testing_block.index("enable_testing()"),
                        testing_block.index("add_test(NAME eor_native_pc_package_test"))

    def test_native_host_core_and_renderer_are_xex_guest_runtime_free(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        native_core = cmake.split("add_library(hulk_native_core STATIC", 1)[1].split(")", 1)[0]
        for source in ("src/eor_guest_memory.cpp", "src/eor_xex_runtime_mode.cpp",
                       "src/eor_fmod_project.cpp", "src/eor_fmod_catalog.cpp",
                       "src/eor_native_audio_xaudio2.cpp", "src/eor_fsb3_xma.cpp",
                       "src/eor_fsb3_xma_stub.cpp"):
            self.assertNotIn(source, native_core)
        adapter = cmake.split("add_library(hulk_xex_compat_core STATIC", 1)[1].split(")", 1)[0]
        self.assertIn("src/eor_guest_memory.cpp", adapter)
        self.assertIn("src/eor_xex_runtime_mode.cpp", adapter)
        self.assertIn("option(HULK_BUILD_XEX_COMPAT_CORE", cmake)
        self.assertIn("option(HULK_BUILD_XBOX_AUDIO_COMPAT", cmake)
        self.assertIn("option(HULK_BUILD_ORIGINAL_ARCHIVE_COMPAT", cmake)
        self.assertIn("hulk_enable_native_host_exceptions(hulk_xex_compat_core)", cmake)
        audio = cmake.split("function(hulk_add_xbox_audio_compat)", 1)[1].split("endfunction()", 1)[0]
        for source in ("src/eor_fmod_project.cpp", "src/eor_fmod_catalog.cpp", "src/eor_native_audio_xaudio2.cpp"):
            self.assertIn(source, audio)
        self.assertIn("target_link_libraries(hulk_xbox_audio_compat PUBLIC hulk_original_archive_compat)", audio)
        self.assertIn("xaudio2 mfplat mfuuid wmcodecdspuuid", audio)
        resources = cmake.split("function(hulk_add_eor_native_resources_target)", 1)[1].split("endfunction()", 1)[0]
        archive = cmake.split("function(hulk_add_original_archive_compat)", 1)[1].split("endfunction()", 1)[0]
        for source in ("src/eor_archive.cpp", "src/eor_usa_index.cpp",
                       "src/eor_original_model_assets.cpp", "src/eor_original_texture_assets.cpp",
                       "src/eor_original_texture_archive_streams.cpp",
                       "src/eor_ui_original_archive_loader.cpp"):
            self.assertIn(source, archive)
            self.assertNotIn(source, resources)
        for source in ("src/eor_model_material_refs.cpp", "src/eor_model_surface_materials.cpp",
                       "src/eor_original_texture_usa.cpp", "src/eor_native_archive_source.cpp",
                       "src/eor_ui_asset_catalog.cpp"):
            self.assertNotIn(source, resources)
        gpu = cmake.split("function(hulk_add_eor_native_gpu_target)", 1)[1].split("endfunction()", 1)[0]
        self.assertNotIn("hulk_xex_compat_core", resources)
        self.assertNotIn("hulk_xbox_audio_compat", resources)
        self.assertNotIn("hulk_xex_compat_core", gpu)
        self.assertNotIn("hulk_xbox_audio_compat", gpu)
        core_mode = cmake.split("if(HULK_NATIVE_CORE_ONLY)", 1)[1].split('option(HULK_WITH_NATIVE_X', 1)[0]
        native_test_loop = core_mode.split("foreach(_test IN ITEMS", 1)[1].split("endforeach()", 1)[0]
        for guest_test in ("eor_guest_memory_range_test", "eor_native_guest_signal_service_test",
                           "eor_xex_guest_context_view_test", "eor_xex_guest_runtime_api_test",
                           "eor_xex_runtime_mode_test", "eor_fmod_project_test",
                           "eor_fmod_catalog_test", "eor_fsb3_bank_test", "eor_fsb3_codec_test",
                           "eor_xma_packet_stream_test", "eor_xma2_context_test"):
            self.assertNotIn(guest_test, native_test_loop)
        compat_block = cmake.split("if(HULK_BUILD_XEX_COMPAT_TESTS)", 1)[1].split(
            "# Keep the existing Release preflight", 1)[0]
        self.assertIn("hulk_xex_compat_core", compat_block)
        self.assertIn("eor_fmod_project_test", compat_block)
        self.assertIn("eor_fsb3_bank_test", compat_block)
        self.assertIn("hulk_xbox_audio_compat", compat_block)
        self.assertIn("eor_xma_packet_stream_test", compat_block)
        self.assertIn("eor_xma2_context_test", compat_block)
        xex_cmake = (ROOT / "native_port/recompiler/CMakeLists.txt").read_text(encoding="utf-8")
        for option in ("HULK_BUILD_XEX_COMPAT_CORE", "HULK_BUILD_XBOX_AUDIO_COMPAT", "HULK_BUILD_ORIGINAL_ARCHIVE_COMPAT", "HULK_ENABLE_XMA_COMPAT_DECODER"):
            self.assertIn("set(" + option + " ON CACHE BOOL", xex_cmake)
        subdir = xex_cmake.index('add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/..')
        for option in ("HULK_BUILD_XEX_COMPAT_CORE", "HULK_BUILD_XBOX_AUDIO_COMPAT", "HULK_BUILD_ORIGINAL_ARCHIVE_COMPAT", "HULK_ENABLE_XMA_COMPAT_DECODER"):
            self.assertLess(xex_cmake.index("set(" + option + " ON CACHE BOOL"), subdir)
        bridge = xex_cmake.index("add_library(hulk_xex_eor_bridge STATIC")
        self.assertIn("hulk_eor_native_gpu hulk_xex_compat_core hulk_xbox_audio_compat", xex_cmake[bridge:])
        self.assertIn("hulk_original_archive_compat", xex_cmake[bridge:])
        self.assertIn("target_link_libraries(incredible_hulk PRIVATE hulk_xex_eor_bridge)", xex_cmake)

    def test_default_native_host_does_not_compile_original_FEV_FSB3_audio_runtime(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        core = cmake.split("add_library(hulk_native_core STATIC", 1)[1].split(")", 1)[0]
        for source in ("src/eor_fmod_project.cpp", "src/eor_fmod_catalog.cpp",
                       "src/eor_native_audio_xaudio2.cpp", "src/eor_fsb3_xma.cpp"):
            self.assertNotIn(source, core)
        self.assertIn('option(HULK_BUILD_XBOX_AUDIO_COMPAT "Build the original FEV/FSB3 audio adapter for transitional runtimes" OFF)', cmake)
        audio = cmake.split("function(hulk_add_xbox_audio_compat)", 1)[1].split("endfunction()", 1)[0]
        for source in ("src/eor_fmod_project.cpp", "src/eor_fmod_catalog.cpp",
                       "src/eor_native_audio_xaudio2.cpp", "src/eor_fsb3_xma_stub.cpp"):
            self.assertIn(source, audio)
        self.assertIn("src/eor_fsb3_xma.cpp", audio)
        self.assertIn("target_link_libraries(hulk_xbox_audio_compat PUBLIC hulk_original_archive_compat)", audio)
        self.assertIn("target_link_libraries(incredible_hulk PRIVATE hulk_xbox_audio_compat)", cmake)
        legacy = cmake.split('option(HULK_WITH_NATIVE_X', 1)[1].split('include(generated/rexglue.cmake)', 1)[0]
        self.assertIn("hulk_add_xbox_audio_compat()", legacy)
        direct = (ROOT / "native_port/recompiler/CMakeLists.txt").read_text(encoding="utf-8")
        subdir = direct.index('add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/..')
        for option in ("HULK_BUILD_XBOX_AUDIO_COMPAT", "HULK_BUILD_ORIGINAL_ARCHIVE_COMPAT", "HULK_ENABLE_XMA_COMPAT_DECODER"):
            self.assertLess(direct.index("set(" + option + " ON CACHE BOOL"), subdir)
        self.assertIn('target_include_directories(hulk_xbox_audio_compat PRIVATE "${ffmpeg_SOURCE_DIR}/include")', direct)
        self.assertNotIn('target_include_directories(hulk_native_core PRIVATE "${ffmpeg_SOURCE_DIR}/include")', direct)

    def test_native_pcm_output_is_independent_of_console_audio_resources(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        core = cmake.split("add_library(hulk_native_core STATIC", 1)[1].split(")", 1)[0]
        for source in ("src/eor_fmod_project.cpp", "src/eor_fmod_catalog.cpp",
                       "src/eor_native_audio_xaudio2.cpp", "src/eor_fsb3_xma.cpp",
                       "src/eor_fsb3_xma_stub.cpp"):
            self.assertNotIn(source, core)
        windows_audio = cmake.split("# Native PC output accepts decoded PCM only", 1)[1].split("endif()", 1)[0]
        self.assertIn("src/eor_native_pcm_audio_xaudio2.cpp", windows_audio)
        self.assertIn("xaudio2", windows_audio)
        source = (ROOT / "native_port/src/eor_native_pcm_audio_xaudio2.cpp").read_text(encoding="utf-8")
        for forbidden in ("eor_fmod_project.h", "eor_fsb3", "eor_archive.h", "xex_guest", "rex/"):
            self.assertNotIn(forbidden, source)
        test = (ROOT / "ci/eor_native_audio_pcm_test.cpp").read_text(encoding="utf-8")
        self.assertIn("ValidNativePcm16", test)
        self.assertIn("NativePcmXAudio2Output", test)

    def test_private_nativepc_release_forces_portable_no_avx_baseline(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        xex_cmake = (ROOT / "native_port/recompiler/CMakeLists.txt").read_text(encoding="utf-8")
        build = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        audit = (ROOT / "ci/audit_hulk_cpu_baseline.py").read_text(encoding="utf-8")
        self.assertIn("$CpuBaseline = '-march=x86-64-v2 -mno-avx -mno-avx2'", build)
        self.assertIn('set(HULK_NATIVE_AVX2 OFF CACHE BOOL', xex_cmake)
        self.assertIn("option(HULK_NATIVE_AVX2", cmake)
        self.assertIn("BASELINE = \"-march=x86-64-v2 -mno-avx -mno-avx2\"", audit)
        self.assertNotIn("-Avx2", workflow)

    def test_pinned_diligent_clang_avx2_default_is_removed_before_compile_database(self):
        patch = (ROOT / "native_port/thirdparty/diligent-vulkan-patches" /
                 "0018-Hulk-remove-global-clang-AVX2-default.patch").read_text(encoding="utf-8")
        prepare = (ROOT / "native_port/tools/prepare_diligent_vulkan.py").read_text(encoding="utf-8")
        self.assertIn('-        set(DILIGENT_CLANG_RELEASE_COMPILE_OPTIONS "-mavx2")', patch)
        self.assertNotIn('+        set(DILIGENT_CLANG_RELEASE_COMPILE_OPTIONS "-mavx2")', patch)
        self.assertIn("if len(patches) != 15:", prepare)
        self.assertIn('"0018-Hulk-remove-global-clang-AVX2-default.patch"', prepare)
        self.assertIn("for old_count in (14, 13, 12, 11, 10, 9):", prepare)
        # The release builder must continue running the strict compiler-command audit.
        build = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        self.assertIn("ci/audit_hulk_cpu_baseline.py", build)
        self.assertNotIn("--allow-diligent-avx2", build)

    def test_runtime_texture_compile_regression_is_in_preflight(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        job = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        self.assertIn("ci/eor_runtime_pixel_image_test.cpp", job)
        self.assertIn("native_port/src/eor_xenos_texture_mips.cpp", job)
        self.assertIn("Runtime XDK texture ownership/decoder regression did not compile", job)
        source = (ROOT / "ci" / "eor_runtime_pixel_image_test.cpp").read_text(encoding="utf-8")
        self.assertIn("#ifdef __cpuid", source)
        self.assertIn("ReadPhysical null_reader=nullptr", source)

    def test_particle2_texture_owner_publication_regression_runs_before_build(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        job = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        self.assertIn("ci/test_gen_native_x_hooks_probe.py", job)
        self.assertIn("ci/eor_original_texture_owner_test.cpp", job)
        self.assertIn("Original ERTexture owner/Particle2 post-call regression failed", job)
        push = text.split("  push:", 1)[1].split("\n  workflow_dispatch:", 1)[0]
        # All checked-in C++ regression fixtures are covered by the ci/*.cpp glob.
        self.assertIn("'ci/*.cpp'", push)
        self.assertIn("'native_port/tools/gen_native_x_hooks.py'", text.split("  push:", 1)[1].split("\n  workflow_dispatch:", 1)[0])

    def test_draw_srb_cache_key_regression_is_in_source_preflight(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("ci/eor_draw_srb_cache_key_test.cpp", text)
        self.assertIn("eor-draw-srb-cache-key-test.exe", text)
        self.assertIn("Original Draw immutable SRB cache-key regression failed", text)

    def test_private_compiler_reporter_regression_runs_before_hook_generation(self):
        build = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        self.assertIn("ci/test_report_hulk_compiler_failure.py", build)
        self.assertLess(build.index("ci/test_report_hulk_compiler_failure.py"),
                        build.index("native_port/recompiler/tools/test_package_runtime.py"))
        workflow = WORKFLOW.read_text(encoding="utf-8")
        push = workflow.split("\n  push:", 1)[1].split("\n  workflow_dispatch:", 1)[0]
        self.assertIn("ci/report_hulk_compiler_failure.py", push)
        # The production reporter is a build input; its Python unit test is not.
        self.assertIn("ci/test_report_hulk_compiler_failure.py", push)
        self.assertIn("ci/build_hulk_nativepc_direct.ps1", push)

    def test_legacy_native_x_profile_test_uses_relocated_profile(self):
        profile_test = (ROOT / "ci" / "test_hulk_present_hook_profile.py").read_text(encoding="utf-8")
        self.assertIn('native_port" / "dev" / "legacy_native_x" / "hulk_native_x_profile.ini', profile_test)
        self.assertNotIn('native_port" / "hulk_native_x_profile.ini', profile_test)
        cmake = (ROOT / "native_port" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn('dev/legacy_native_x/hulk_native_x_profile.ini', cmake)


    def test_incremental_cache_helpers_trigger_the_existing_windows_validation(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        push = text.split("  push:", 1)[1].split("\n  workflow_dispatch:", 1)[0]
        self.assertIn("'ci/private_compiler_cache.py'", push)
        self.assertIn("'ci/private_codegen_cache.py'", push)

    def test_existing_windows_build_restores_and_persists_authenticated_incremental_caches(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        job = text.split("  native_port:", 1)[1].split("\\n  pc2008_asi:", 1)[0]
        restore = job.index("Restore authenticated private NativePC incremental caches")
        build = job.index("Build direct XEXRecomp guest and existing EoR Vulkan host as one NativePC executable")
        persist = job.index("Persist changed private NativePC incremental caches")
        package = job.index("Verify source-free direct NativePC runtime ZIP")
        self.assertLess(restore, build)
        self.assertLess(build, persist)
        self.assertLess(persist, package)
        for required in (
            "Hulk-Private-Sccache-v1-win64-retail",
            "Hulk-Private-Codegen-v1-win64-retail",
            "python ci/private_compiler_cache.py restore $sccacheDir $compilerArchive",
            "id: restore_private_cache",
            "'restored=true' | Add-Content -LiteralPath $env:GITHUB_OUTPUT -Encoding utf8",
            "steps.restore_private_cache.outcome == 'failure'",
            "continuing with a clean compiler build",
            "private_compiler_cache.py fingerprint",
            "private_compiler_cache.py pack",
            "private_codegen_cache.py self-test",
            "HULK_SCCACHE_EXE=$sccacheExe",
            "HULK_CODEGEN_CACHE_INPUT=$codegenArchive",
            "SCCACHE_CACHE_SIZE=1536M",
            "sccache-v0.10.0-x86_64-pc-windows-msvc.zip",
            "6D8823B5C13E0DBA776D88C537229256ECB2F01A1D775B507FD141CB55D30578",
            "failed SHA-256 or size verification",
            "Select-Object -Skip 2",
            "$env:GITHUB_RUN_ID",
            "$env:GITHUB_RUN_ATTEMPT",
        ):
            self.assertIn(required, job)
        self.assertNotIn("actions/cache@", job)
        self.assertIn("continue-on-error: true", job)
        self.assertIn("steps.restore_private_cache.outputs.restored == 'true'", job)

    def test_native_port_binary_delivery_is_private_only(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        job = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        self.assertIn("repos/AD010/hulk-cloud", job)
        self.assertIn("gh release upload hulk-ci-input-on-publish", job)
        self.assertNotIn("actions/upload-artifact@", job)
        self.assertIn("HULK_PINNED_XEX_SHA256", job)

    def test_private_eor_inputs_restore_bank_recovery_and_pc_ui_authentication(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        job = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        self.assertIn("Hulk-EoR-Offline-USA.zip", job)
        self.assertIn("--check-pack", job)
        self.assertIn("--recover-from-release", job)
        self.assertIn("--decode-pc-ui", job)
        self.assertIn("HEORPCU1.bin", job)
        self.assertIn("e757e92c5751917fdfec5d18417a454aabfc4c85", job)

    def test_verified_private_portable_zip_pipeline_is_restored(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        job = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        package = (ROOT / "native_port/recompiler/tools/package_runtime.py").read_text(encoding="utf-8")
        for required in (
            "Authenticate private USA EoR banks and original PC UI bank",
            "Download and authenticate original USA XEX",
            "Build direct XEXRecomp guest and existing EoR Vulkan host as one NativePC executable",
            "Verify source-free direct NativePC runtime ZIP",
            "native_port/recompiler/tools/package_runtime.py --verify-archive",
            "Hulk-NativePC-Vulkan-PresentFix-$shortSha.zip",
            "ZIP SHA256:",
        ):
            self.assertIn(required, job)
        self.assertNotIn("Download and verify prior private USA game data", job)
        self.assertNotIn("ci/extract_verified_hulk_game_data.py", job)
        self.assertIn("NATIVEPC-MANIFEST.json", package)
        self.assertIn("('data/', 'assets/')", package)
        self.assertIn("eor_offline/", package)
        self.assertIn("Hulk-EoR-Offline-USA.zip", job)
        self.assertIn("Hulk-NativePC-Vulkan(?:-PresentFix-[0-9a-f]{12})?\\.zip", job)
        self.assertIn("--check-pack", job)
        self.assertIn("--recover-from-release", job)
        delivery = job.split("      - name: Deliver verified NativePC ZIP", 1)[1].split(
            "      - name: Save NativePC diagnostics privately on failure", 1)[0]
        self.assertIn("gh release upload hulk-ci-input-on-publish", delivery)
        self.assertIn("Refusing to overwrite an existing versioned NativePC ZIP", delivery)
        self.assertIn("for ($attempt = 1; $attempt -le 5; $attempt++)", delivery)
        self.assertIn("gh release download hulk-ci-input-on-publish", delivery)
        self.assertIn("Get-FileHash -LiteralPath $remotePath -Algorithm SHA256", delivery)
        self.assertIn("$remoteHash -cne $localDigest", delivery)
        self.assertIn("Start-Sleep -Seconds", delivery)
        self.assertNotRegex(delivery, r"gh release upload[^\r\n]*--clobber")
        self.assertNotIn("actions/upload-artifact@", job)
        self.assertNotIn("Hulk-NativePC-Compiled-", job)

    def test_eor_vulkan_graphics_path_does_not_link_xenos_gpu_or_legacy_native_x(self):
        cmake = (ROOT / "native_port" / "CMakeLists.txt").read_text(encoding="utf-8")
        setup = cmake.split("if(HULK_EOR_EMBEDDED_GUEST_SYNC)", 1)[1].split(
            "# Native Vulkan renderer integration", 1)[0]
        self.assertIn("elseif(HULK_EOR_ONLY)\n    # ReX remains only", setup)
        eor_only_setup = setup.split("elseif(HULK_EOR_ONLY)", 1)[1].split("\nelse()\n", 1)[0]
        self.assertIn("rexglue_setup_target(incredible_hulk)", eor_only_setup)
        self.assertNotIn("GPU_PLUGINS xenos", eor_only_setup)
        self.assertIn('if(NOT HULK_EOR_ONLY)\n    target_include_directories(incredible_hulk PRIVATE', cmake)
        standalone = cmake.split("if(HULK_NATIVE_EOR_VULKAN_ONLY)", 1)[1].split(
            "if(HULK_NATIVE_CORE_ONLY)", 1)[0]
        self.assertNotIn("native_x_renderer", standalone)
        self.assertNotIn("rexglue_setup_target", standalone)
        self.assertIn("hulk_configure_diligent_cpu_isa()", standalone)

    def test_nativepc_runtime_zip_excludes_xbox_data_and_game_images(self):
        package = (ROOT / "native_port/recompiler/tools/package_runtime.py").read_text(encoding="utf-8")
        builder = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        host = (ROOT / "native_port/recompiler/src/common/hulk_native_eor_host.cpp").read_text(encoding="utf-8")
        self.assertIn("FORBIDDEN_GAME_SUFFIXES", package)
        self.assertIn("('data/', 'assets/')", package)
        self.assertIn("eor_offline/", package)
        self.assertNotIn("default.xex", package)
        self.assertNotIn("USA_INDEX_SHA256", package)
        self.assertNotIn("$ExpectedIndex", builder)
        self.assertIn("default.xex", builder)
        self.assertIn("private build-time PPC translation input", builder)
        self.assertIn('const auto source=app::ExeDir()/L"eor_offline";', host)

    def test_nativepc_release_inventory_and_import_gate_reject_xenos_gpu(self):
        package = (ROOT / "native_port/recompiler/tools/package_runtime.py").read_text(encoding="utf-8")
        build = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        imports = (ROOT / "ci/audit_hulk_runtime_imports.py").read_text(encoding="utf-8")
        self.assertIn("'rexruntime.dll'", package)
        self.assertIn("'rexgpu-xenos.dll'", package)
        self.assertIn("'HulkXexNative.exe'", package)
        self.assertIn("audit_hulk_runtime_imports.py", build)
        self.assertIn("'--strict'", build)
        self.assertTrue(any(token in imports for token in ("unresolved_external", "unresolved", "missing")))

    def test_eor_native_input_uses_the_existing_no_overlay_menu_contract(self):
        input_source = (ROOT / "native_port/src/launcher/native_input_win.cpp").read_text(encoding="utf-8")
        menu_header_path = ROOT / "native_port/dev/legacy_native_x/pc_menu.h"
        menu_header = menu_header_path.read_text(encoding="utf-8")
        self.assertIn("#if defined(HULK_EOR_ONLY)", input_source)
        self.assertIn('#include "../../dev/legacy_native_x/pc_menu.h"', input_source)
        self.assertIn("#if defined(HULK_EOR_ONLY)", menu_header)
        self.assertIn("inline bool PcMenuIsOpen() noexcept {return false;}", menu_header)
        self.assertTrue(menu_header_path.is_file())

    def test_windows_eor_nativepc_owns_keyboard_mouse_and_pc_prompt_slot_by_default(self):
        input_source = (ROOT / "native_port/src/launcher/native_input_win.cpp").read_text(encoding="utf-8")
        self.assertIn("#if defined(_WIN32) && defined(HULK_EOR_ONLY)", input_source)
        self.assertIn("REXCVAR_DEFINE_BOOL(hulk_native_mnk, true", input_source)
        self.assertIn("bool NativeInputOwnsSlotZero()", input_source)
        self.assertIn("return NativeInputEnabled() && REXCVAR_GET(hulk_native_mnk_force);", input_source)
        self.assertIn("PublishPcPromptInput(NativeInputOwnsSlotZero())", input_source)
        self.assertIn("eor::ui::PublishPcPromptInput(true);", input_source)
        self.assertIn("bool NativeInputEnabled()", input_source)


    def test_diligent_avx2_is_explicit_and_scoped(self):
        cmake = (ROOT / "native_port" / "CMakeLists.txt").read_text(encoding="utf-8")
        build = (ROOT / "native_port" / "BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        audit = (ROOT / "ci" / "audit_hulk_cpu_baseline.py").read_text(encoding="utf-8")
        self.assertIn('option(HULK_NATIVE_AVX2 "Enable AVX2 for Diligent Vulkan backend only', cmake)
        self.assertIn('target_compile_options(Diligent-GraphicsEngineVk-static PRIVATE /arch:AVX2)', cmake)
        self.assertIn('target_compile_options(Diligent-GraphicsEngineVk-static PRIVATE -mavx2)', cmake)
        self.assertIn('[switch]$Avx2', build)
        self.assertIn("-DHULK_NATIVE_AVX2=ON", build)
        self.assertIn("--allow-diligent-avx2", build)
        self.assertIn("allow_diligent_avx2", audit)

    def test_xenos_gamma_component_mask_reaches_every_production_pso_callsite(self):
        source_root = ROOT / "native_port" / "src"
        stale = ("original_xbox_cube_gamma_mask", "xbox_cube_gamma_mask")
        offenders = []
        for path in source_root.rglob("*"):
            if path.suffix not in (".h", ".hpp", ".cpp", ".cc"):
                continue
            content = path.read_text(encoding="utf-8")
            if any(symbol in content for symbol in stale):
                offenders.append(path.relative_to(ROOT).as_posix())
        self.assertEqual(offenders, [], "stale 16-bit gamma mask identifiers remain: " + ", ".join(offenders))

        pipeline = (source_root / "eor_diligent_original_pipeline.cpp").read_text(encoding="utf-8")
        pass_header = (source_root / "eor_diligent_original_pipeline.h").read_text(encoding="utf-8")
        shader_header = (source_root / "eor_diligent_spirv_shaders.h").read_text(encoding="utf-8")
        shader_impl = (source_root / "eor_diligent_spirv_shaders.cpp").read_text(encoding="utf-8")
        lowerer = (source_root / "eor_spirv_cube_gamma.h").read_text(encoding="utf-8")
        self.assertIn("pass.original_xenos_gamma_component_mask,pass.original_rect_list", pipeline)
        self.assertIn("uint64_t original_xenos_gamma_component_mask=0", pass_header)
        self.assertIn("uint64_t xenos_gamma_component_mask=0", shader_header)
        self.assertIn("std::tuple<aot::Digest,aot::Stage,uint64_t", shader_impl)
        self.assertIn("uint64_t gamma_components_per_slot", lowerer)
        self.assertIn("handled!=gamma_components_per_slot", lowerer)

    def test_renderer_changes_get_a_bounded_native_port_push_gate(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:", text)
        self.assertIn("\n  push:", text)
        self.assertNotIn("\n  pull_request:", text)
        push = text.split("\n  push:", 1)[1].split("\n  workflow_dispatch:", 1)[0]
        for required in (
            ".github/workflows/hulk-free-windows.yml",
            "'ci/*.cpp'",
            "'native_port/src/**'",
            "'native_port/tests/**'",
            "ci/build_hulk_nativepc_direct.ps1",
            "'native_port/recompiler/**'",
        ):
            self.assertIn(required, push)
        # Keep the push gate limited to source/build architecture guards and
        # source-recovered subsystem regressions. These checks are intentionally
        # runnable on their own source changes so broken contracts cannot hide.
        for required_gate_test in (
            "ci/test_hulk_xex_context_bridge.py",
            "ci/test_hulk_xex_eor_bridge_source_ownership.py",
            "ci/test_report_hulk_compiler_failure.py",
            "ci/test_hulk_native_port_workflow.py",
            "ci/test_hulk_xma2_context.py",
            "ci/test_hulk_xma_packet_stream.py",
        ):
            self.assertIn(f"'{required_gate_test}'", push)
        # Broad diagnostic suites stay excluded from the full Windows build.
        self.assertNotIn("ci/test_hulk_rectlist_gpu_preflight.py", push)
        self.assertIn("ci/report_hulk_compiler_failure.py", push)
        self.assertIn("native_port/tests/xenos_cube_gamma_curve_test.cpp", text)
        self.assertIn("default: native_port", text)
        self.assertIn("github.event_name == 'push'", text)
        self.assertNotIn("xbox_nativepc", text)
        self.assertNotIn("\n  build:", text)
        native = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        self.assertIn("github.event_name == 'push'", native)
        self.assertIn("inputs.target == 'native_port'", native)
        self.assertIn("hulk-native-port-windows", text)
        self.assertIn("cancel-in-progress: false", text)
        self.assertNotIn("-Avx2", text)
        xex_cmake = (ROOT / "native_port/recompiler/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("add_xex_image(incredible_hulk default.xex game.toml", xex_cmake)
        self.assertNotIn("HulkXexNative.exe", text)
        self.assertIn("github.event_name == 'workflow_dispatch' && inputs.target == 'pc2008_asi'", text)

    def test_runtime_texture_capture_reports_failures_for_every_verified_admission_path(self):
        bridge = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
        admission = bridge.split("const bool capture_authorized=", 1)[1].split(";", 1)[0]
        for proof in (
            "kind==Kind::EndVertices",
            "frontend_quad",
            "raw_wrapper_verified",
            "engine_indexed",
            "live_texture_header_verified",
        ):
            self.assertIn(proof, admission)
        self.assertIn("if(capture_authorized && runtime_object", bridge)
        self.assertIn("if(capture_authorized && !admitted)", bridge)
        self.assertIn("authorized={} header={} engine_indexed={} raw_wrapper={} frontend_quad={} immediate={}", bridge)
        self.assertNotIn("if(live_texture_header_verified && !admitted)", bridge)


    def test_direct_nativepc_resolves_authenticated_game_data_root_before_eor_startup(self):
        host = (ROOT / "native_port/recompiler/src/common/hulk_native_eor_host.cpp").read_text(encoding="utf-8")
        self.assertIn('rex::cvar::Query<std::string>("game_data_root")', host)
        self.assertIn("hulk::assets::LocateOrSelectGameData(", host)
        self.assertIn("hulk::eor::source::FindPinnedUsaIndex(root)", host)
        self.assertIn("FindPinnedUsaIndex(candidate).has_value()", host)
        asset_header = (ROOT / "native_port/src/assets_locator.h").read_text(encoding="utf-8")
        asset_locator = (ROOT / "native_port/src/assets_locator.cpp").read_text(encoding="utf-8")
        self.assertIn("validate_data_root", asset_header)
        self.assertIn("const auto acceptable=", asset_locator)
        self.assertIn("SelectUsaIndex(services.validate_data_root)", asset_locator)
        self.assertIn("if(!accepted)", asset_locator)
        self.assertNotIn("GetOpenFileNameW(&request)", host)
        asset_locator = (ROOT / "native_port/src/assets_locator.cpp").read_text(encoding="utf-8")
        self.assertIn("std::optional<std::filesystem::path> PublishGameDataRoot(", asset_locator)
        self.assertIn('services.set_option("game_data_root",Utf8Generic(absolute))', asset_locator)
        self.assertIn("config::SaveGameDataRoot(config_toml,absolute)", asset_locator)
        self.assertIn("auto published=PublishGameDataRoot(candidate,config_toml,services)", asset_locator)
        self.assertIn("AuditUsIndex(result,services)", asset_locator)
        self.assertIn("kPinnedUsaIndexSha256", asset_locator)
        self.assertIn("InstallOriginalEorGameAssetRoot(*assets)", host)
        self.assertNotIn('const auto assets=app::ExeDir()/L"assets";', host)
        help_source = (ROOT / "native_port/recompiler/src/common/game_info.cpp").read_text(encoding="utf-8")
        self.assertIn("Select the original USA INDEX.IND", help_source)

    def test_exclusive_eor_startup_preserves_exact_failure_reason_without_xex_gpu_fallback(self):
        host_header = (ROOT / "native_port/src/eor_win32_vulkan_host.h").read_text(encoding="utf-8")
        host = (ROOT / "native_port/src/eor_win32_vulkan_host.cpp").read_text(encoding="utf-8")
        startup = (ROOT / "native_port/src/eor_win32_startup.cpp").read_text(encoding="utf-8")
        bridge = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
        self.assertIn("FailureReason() const noexcept", host_header)
        for failure in (
            "Diligent Vulkan engine factory is unavailable",
            "Vulkan physical-device/device/context creation failed",
            "Win32 Vulkan surface/swapchain creation failed",
            "native Vulkan color-transfer initialization failed",
        ):
            self.assertIn(failure, host)
        self.assertIn("host->FailureReason()", startup)
        self.assertIn("StartExclusiveEorFrames(std::move(host),std::move(services.post),&session_failure)", startup)
        for failure in (
            "the required NativePC models.hpk/textures.hpk packages are missing or incomplete",
            "the original USA shader identity catalog was not installed",
            "the original USA ShaderEffects/effect-pass catalog was not installed",
        ):
            self.assertIn(failure, bridge)
        self.assertNotIn("rexgpu-xenos", host_header + host + startup)
        self.assertNotIn("GPU_PLUGINS xenos", startup)

    def test_native_havok_packfile_core_is_independent_of_index_arc_reader(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        header = (ROOT / "native_port/src/eor_havok_packfile.h").read_text(encoding="utf-8")
        compat_header = (ROOT / "native_port/src/eor_havok_archive_compat.h").read_text(encoding="utf-8")
        native_core = cmake.split("add_library(hulk_native_core STATIC", 1)[1].split(")", 1)[0]
        archive_compat = cmake.split("add_library(hulk_original_archive_compat STATIC", 1)[1].split(")", 1)[0]
        self.assertIn("src/eor_havok_packfile.cpp", native_core)
        self.assertNotIn("src/eor_havok_archive_compat.cpp", native_core)
        self.assertIn("src/eor_havok_archive_compat.cpp", archive_compat)
        self.assertNotIn('#include "eor_archive.h"', header)
        self.assertNotIn("ReadIndexedMopp", header)
        self.assertNotIn("ReadIndexedTyped", header)
        self.assertNotIn("ReadIndexed(", header)
        self.assertIn('#include "eor_archive.h"', compat_header)
        self.assertIn("ReadIndexedMopp", compat_header)
        self.assertIn("ReadIndexedTyped", compat_header)
        self.assertIn("ReadIndexed(", compat_header)


    def test_native_havok_ctest_failure_report_is_limited_to_known_host_tests(self):
        direct = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        self.assertIn("Write-SafeNativeHavokCtestFailures", direct)
        self.assertIn("eor_native_havok_heap_test", direct)
        self.assertIn("eor_native_havok_backend_test", direct)
        self.assertIn("eor_native_havok_packfile_image_test", direct)
        self.assertIn("eor_native_havok_scheduler_test", direct)
        self.assertIn("eor_native_havok_fixed_provider_test", direct)
        self.assertIn("[HULK/CTEST-FAIL] failed-test=unclassified", direct)
        self.assertNotIn("Write-Host $line", direct)


    def test_native_xex_ctest_failure_summary_only_reports_xex_test_names(self):
        direct = (ROOT / "ci/build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        self.assertIn("Write-SafeNativeXexCtestFailures", direct)
        self.assertIn("[HULK/XEX-CTEST-FAIL] failed-test=unclassified", direct)
        self.assertIn("hulk_xex_[A-Za-z0-9_]+", direct)
        self.assertNotIn("Write-Host $line", direct)


if __name__ == "__main__":
    unittest.main()
