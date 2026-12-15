#!/usr/bin/env python3
"""Guard the unified standalone NativePC Actions build."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
WORKFLOW = ROOT / ".github" / "workflows" / "hulk-free-windows.yml"


class NativePortWorkflowTests(unittest.TestCase):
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
        build = (ROOT / "native_port/BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        self.assertIn("cancel-in-progress: false", workflow)
        self.assertNotIn("cancel-in-progress: true", workflow)
        for command in (
            "@('--build', $BuildDir, '--target', 'rexglue', '--parallel', '4')",
            "@('--build', 'out/build/win-amd64', '--config', 'Release', '--target', 'install', '--parallel', '4')",
            "@('--build', $TestDir, '--parallel', '4')",
            "@('--build', $BuildDir, '--target', 'incredible_hulk_stage_dlls', '--parallel', '4')",
            "@('--build', $BuildDir, '--parallel', '4')",
        ):
            self.assertIn(command, build)

    def test_release_target_enumeration_uses_cmake_selected_ninja(self):
        build = (ROOT / "native_port/BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        self.assertIn("CMAKE_MAKE_PROGRAM", build)
        self.assertIn("CMAKE_GENERATOR:INTERNAL=Ninja", build)
        self.assertIn("$BuildNinja = Join-Path $BuildDir 'build.ninja'", build)
        self.assertIn("$Ninja = $makeProgramMatch.Groups[1].Value.Trim()", build)
        self.assertIn('Write-Host ("RUN: ninja -C $BuildDir -t targets all")', build)
        self.assertIn("@(& $Ninja -C $BuildDir -t targets all)", build)
        self.assertNotIn("@(& ninja -C $BuildDir -t targets all)", build)
        self.assertIn("Invoke-Checked $Ninja (@('-C', $BuildDir, '-j', '4') + $nativeObjectTargets) $Source", build)
        self.assertIn("if ([IO.Path]::GetFileName($exe) -match '^ninja(?:[.]exe)?$')", build)
    def test_existing_nativepc_application_is_the_only_primary_game_target(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:", text)
        self.assertIn("default: native_port", text)
        self.assertIn("- native_port", text)
        self.assertIn("inputs.target == 'native_port'", text)
        self.assertNotIn("xbox_nativepc", text)
        self.assertNotIn("HulkXexNative.exe", text)
        self.assertNotIn("Hulk NativePC - standalone USA XEXRecomp", text)
        self.assertNotIn("\n  build:", text)
        self.assertIn("github.event_name == 'push'", text)
        native = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        self.assertIn("native_port/BUILD_WINDOWS.ps1 -GameRoot $gameRoot -EorNative", native)
        self.assertIn("native_port/out/HULK_NATIVE_PC_TEST", native)
        self.assertIn("incredible_hulk.exe", native)
        self.assertIn("((github.event_name == 'push') || (github.event_name == 'workflow_dispatch' && inputs.target == 'native_port'))", native)

    def test_native_port_actions_expressions_are_not_escaped(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        job = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        self.assertNotIn(r"\${{", job)
        self.assertIn("ref: ${{ github.sha }}", job)
        self.assertIn("GH_TOKEN: ${{ secrets.HULK_PRIVATE_REPO_TOKEN }}", job)

    def test_existing_application_builder_is_invoked(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("native_port/BUILD_WINDOWS.ps1 -GameRoot $gameRoot -EorNative", text)
        self.assertNotIn("-EorNative -Avx2", text)
        self.assertIn("native_port/out/HULK_NATIVE_PC_TEST", text)
        self.assertIn("incredible_hulk.exe", text)
        job = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        self.assertNotIn("HulkXexNative.exe", job)

    def test_native_host_exception_handling_is_limited_to_required_translation_units(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        scoped = cmake.split("if(MSVC)", 1)[1].split("if(WIN32)", 1)[0]
        self.assertIn("src/eor_xex_runtime_mode.cpp", scoped)
        self.assertIn("src/native_game_data_root_store.cpp", scoped)
        self.assertIn("src/assets_locator.cpp", scoped)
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
        self.assertNotIn("hulk_enable_native_host_exceptions(HulkXexNative)", cmake)

    def test_private_nativepc_release_forces_portable_no_avx_baseline(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        build = (ROOT / "native_port/BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        audit = (ROOT / "ci/audit_hulk_cpu_baseline.py").read_text(encoding="utf-8")
        self.assertIn("native_port/BUILD_WINDOWS.ps1 -GameRoot $gameRoot -EorNative", workflow)
        self.assertNotIn("-EorNative -Avx2", workflow)
        self.assertIn('set(HULK_NATIVE_AVX2 OFF CACHE BOOL', (ROOT / "xexrecomp_port/CMakeLists.txt").read_text(encoding="utf-8"))
        self.assertIn("option(HULK_NATIVE_AVX2", cmake)
        self.assertIn("$CpuBaseline = '-march=x86-64-v2 -mno-avx -mno-avx2'", build)
        self.assertIn("BASELINE = \"-march=x86-64-v2 -mno-avx -mno-avx2\"", audit)
        self.assertNotIn("-Avx2", workflow)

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
        self.assertIn("ci/eor_original_texture_owner_test.cpp", text.split("  push:", 1)[1].split("\n  workflow_dispatch:", 1)[0])
        self.assertIn("'native_port/tools/gen_native_x_hooks.py'", text.split("  push:", 1)[1].split("\n  workflow_dispatch:", 1)[0])

    def test_draw_srb_cache_key_regression_is_in_source_preflight(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("ci/eor_draw_srb_cache_key_test.cpp", text)
        self.assertIn("eor-draw-srb-cache-key-test.exe", text)
        self.assertIn("Original Draw immutable SRB cache-key regression failed", text)

    def test_private_compiler_reporter_regression_runs_before_hook_generation(self):
        build = (ROOT / "native_port" / "BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        self.assertIn("ci/test_report_hulk_compiler_failure.py", build)
        self.assertLess(build.index("test_report_hulk_compiler_failure.py"),
                        build.index("test_gen_native_x_hooks_probe.py"))
        workflow = WORKFLOW.read_text(encoding="utf-8")
        push = workflow.split("\n  push:", 1)[1].split("\n  workflow_dispatch:", 1)[0]
        self.assertIn("ci/report_hulk_compiler_failure.py", push)
        self.assertIn("ci/test_report_hulk_compiler_failure.py", push)
        self.assertIn("native_port/BUILD_WINDOWS.ps1", push)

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
        job = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        restore = job.index("Restore authenticated private NativePC incremental caches")
        build = job.index("Build the existing native_port EoR Windows application")
        persist = job.index("Persist changed private NativePC incremental caches")
        package = job.index("Verify source-free NativePC runtime ZIP")
        self.assertLess(restore, build)
        self.assertLess(build, persist)
        self.assertLess(persist, package)
        for required in (
            "Hulk-Private-Sccache-v1-win64-retail",
            "Hulk-Private-Codegen-v1-win64-retail",
            "private_compiler_cache.py restore",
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
            "HULK_CODEGEN_CACHE_OUTPUT=",
            "SCCACHE_CACHE_SIZE=1536M",
            "sccache-v0.10.0-x86_64-pc-windows-msvc.zip",
            "6D8823B5C13E0DBA776D88C537229256ECB2F01A1D775B507FD141CB55D30578",
            "failed SHA-256 or size verification",
            "Select-Object -Skip 2",
            "skipped a redundant 1.5 GiB upload",
            "$env:GITHUB_RUN_ID",
            "$env:GITHUB_RUN_ATTEMPT",
        ):
            self.assertIn(required, job)
        self.assertNotIn("python ci/private_compiler_cache.py restore $compilerArchive $sccacheDir", job)
        self.assertNotIn("actions/cache@", job)
        self.assertIn("continue-on-error: true", job)
        self.assertIn("steps.restore_private_cache.outputs.restored == 'true'", job)
        self.assertIn("if: success() && steps.build_application.outcome == 'success' && steps.restore_private_cache.outcome == 'success'", job)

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
        for required in (
            "git diff --quiet HEAD -- native_port/src native_port/CMakeLists.txt native_port/incredible_hulk.toml",
            "artifacts/Hulk-NativePC-Vulkan.zip",
            "python ci/test_verify_hulk_release.py",
            "python ci/verify_hulk_release.py $runtimeZip",
            "Hulk-NativePC-Vulkan-PresentFix-$shortSha.zip",
            "--pc-ui-bank $rawUi --game-root $deliverGame",
            "--verify-final",
            "build_manifest.json",
            "game/DATA/INDEX.IND",
            "ZIP SHA256:",
        ):
            self.assertIn(required, job)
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

    def test_nativepc_final_game_payload_has_no_xex_and_uses_pinned_usa_index(self):
        locator = (ROOT / "native_port" / "src/assets_locator.cpp").read_text(encoding="utf-8")
        staging = (ROOT / "ci" / "stage_hulk_private_eor_pack.py").read_text(encoding="utf-8")
        build = (ROOT / "native_port" / "BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        self.assertIn("ContainsUsaIndex", locator)
        self.assertNotIn("default.xex", locator)
        self.assertIn("USA_INDEX_SHA256", staging)
        self.assertIn("FORBIDDEN_GAME_SUFFIXES", staging)
        self.assertNotIn("game/default.xex", staging)
        self.assertIn("$ForbiddenGameExtensions", build)
        self.assertIn("$ExpectedUsaIndexSha256", build)

    def test_nativepc_release_inventory_and_import_gate_reject_xenos_gpu(self):
        inventory = (ROOT / "ci" / "hulk_release_inventory.py").read_text(encoding="utf-8")
        verify = (ROOT / "ci" / "verify_hulk_release.py").read_text(encoding="utf-8")
        build = (ROOT / "native_port" / "BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        self.assertIn("return set(BASE_FILES)", inventory)
        self.assertIn("Independent NativePC still imports an SDK GPU plugin", verify)
        self.assertIn("if (-not $NativeXLink) { $RuntimeDlls += 'rexgpu-xenos.dll' }", build)
        self.assertNotIn("if (-not $EmbeddedGuestSync) { $RuntimeDlls += 'rexgpu-xenos.dll' }", build)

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
            "ci/eor_native_prefix_queue_test.cpp",
            "ci/eor_native_guest_signal_service_test.cpp",
            "ci/eor_runtime_pixel_image_test.cpp",
            "ci/test_hulk_xex_context_bridge.py",
            "ci/test_hulk_rectlist_gpu_preflight.py",
            "native_port/tests/xenos_cube_gamma_curve_test.cpp",
            "native_port/src/eor_diligent_*",
            "native_port/src/eor_runtime_pixel_image.*",
            "native_port/src/eor_native_frame_executor.*",
            "native_port/src/eor_xdk_*",
            "native_port/src/eor_usa_material_textures.*",
        ):
            self.assertIn(required, push)
        self.assertIn("default: native_port", text)
        self.assertIn("github.event_name == 'push'", text)
        self.assertNotIn("xbox_nativepc", text)
        self.assertNotIn("HulkXexNative.exe", text)
        self.assertNotIn("\n  build:", text)
        native = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        self.assertIn("github.event_name == 'push'", native)
        self.assertIn("inputs.target == 'native_port'", native)
        self.assertIn("hulk-native-port-windows", text)
        self.assertIn("cancel-in-progress: false", text)
        self.assertNotIn("-Avx2", text)
        native_cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("add_executable(incredible_hulk", native_cmake)
        self.assertNotIn("HulkXexNative", text)
        # The original Windows PC ASI remains a separate opt-in project.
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

if __name__ == "__main__":
    unittest.main()
)", build)

    def test_existing_nativepc_application_is_the_only_primary_game_target(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:", text)
        self.assertIn("default: native_port", text)
        self.assertIn("- native_port", text)
        self.assertIn("inputs.target == 'native_port'", text)
        self.assertNotIn("xbox_nativepc", text)
        self.assertNotIn("HulkXexNative.exe", text)
        self.assertNotIn("Hulk NativePC - standalone USA XEXRecomp", text)
        self.assertNotIn("\n  build:", text)
        self.assertIn("github.event_name == 'push'", text)
        native = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        self.assertIn("native_port/BUILD_WINDOWS.ps1 -GameRoot $gameRoot -EorNative", native)
        self.assertIn("native_port/out/HULK_NATIVE_PC_TEST", native)
        self.assertIn("incredible_hulk.exe", native)
        self.assertIn("((github.event_name == 'push') || (github.event_name == 'workflow_dispatch' && inputs.target == 'native_port'))", native)

    def test_native_port_actions_expressions_are_not_escaped(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        job = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        self.assertNotIn(r"\${{", job)
        self.assertIn("ref: ${{ github.sha }}", job)
        self.assertIn("GH_TOKEN: ${{ secrets.HULK_PRIVATE_REPO_TOKEN }}", job)

    def test_existing_application_builder_is_invoked(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("native_port/BUILD_WINDOWS.ps1 -GameRoot $gameRoot -EorNative", text)
        self.assertNotIn("-EorNative -Avx2", text)
        self.assertIn("native_port/out/HULK_NATIVE_PC_TEST", text)
        self.assertIn("incredible_hulk.exe", text)
        job = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        self.assertNotIn("HulkXexNative.exe", job)

    def test_native_host_exception_handling_is_limited_to_required_translation_units(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        scoped = cmake.split("if(MSVC)", 1)[1].split("if(WIN32)", 1)[0]
        self.assertIn("src/eor_xex_runtime_mode.cpp", scoped)
        self.assertIn("src/native_game_data_root_store.cpp", scoped)
        self.assertIn("src/assets_locator.cpp", scoped)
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
        self.assertNotIn("hulk_enable_native_host_exceptions(HulkXexNative)", cmake)

    def test_private_nativepc_release_forces_portable_no_avx_baseline(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        build = (ROOT / "native_port/BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        audit = (ROOT / "ci/audit_hulk_cpu_baseline.py").read_text(encoding="utf-8")
        self.assertIn("native_port/BUILD_WINDOWS.ps1 -GameRoot $gameRoot -EorNative", workflow)
        self.assertNotIn("-EorNative -Avx2", workflow)
        self.assertIn('set(HULK_NATIVE_AVX2 OFF CACHE BOOL', (ROOT / "xexrecomp_port/CMakeLists.txt").read_text(encoding="utf-8"))
        self.assertIn("option(HULK_NATIVE_AVX2", cmake)
        self.assertIn("$CpuBaseline = '-march=x86-64-v2 -mno-avx -mno-avx2'", build)
        self.assertIn("BASELINE = \"-march=x86-64-v2 -mno-avx -mno-avx2\"", audit)
        self.assertNotIn("-Avx2", workflow)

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
        self.assertIn("ci/eor_original_texture_owner_test.cpp", text.split("  push:", 1)[1].split("\n  workflow_dispatch:", 1)[0])
        self.assertIn("'native_port/tools/gen_native_x_hooks.py'", text.split("  push:", 1)[1].split("\n  workflow_dispatch:", 1)[0])

    def test_draw_srb_cache_key_regression_is_in_source_preflight(self):
        text = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("ci/eor_draw_srb_cache_key_test.cpp", text)
        self.assertIn("eor-draw-srb-cache-key-test.exe", text)
        self.assertIn("Original Draw immutable SRB cache-key regression failed", text)

    def test_private_compiler_reporter_regression_runs_before_hook_generation(self):
        build = (ROOT / "native_port" / "BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        self.assertIn("ci/test_report_hulk_compiler_failure.py", build)
        self.assertLess(build.index("test_report_hulk_compiler_failure.py"),
                        build.index("test_gen_native_x_hooks_probe.py"))
        workflow = WORKFLOW.read_text(encoding="utf-8")
        push = workflow.split("\n  push:", 1)[1].split("\n  workflow_dispatch:", 1)[0]
        self.assertIn("ci/report_hulk_compiler_failure.py", push)
        self.assertIn("ci/test_report_hulk_compiler_failure.py", push)
        self.assertIn("native_port/BUILD_WINDOWS.ps1", push)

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
        job = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        restore = job.index("Restore authenticated private NativePC incremental caches")
        build = job.index("Build the existing native_port EoR Windows application")
        persist = job.index("Persist changed private NativePC incremental caches")
        package = job.index("Verify source-free NativePC runtime ZIP")
        self.assertLess(restore, build)
        self.assertLess(build, persist)
        self.assertLess(persist, package)
        for required in (
            "Hulk-Private-Sccache-v1-win64-retail",
            "Hulk-Private-Codegen-v1-win64-retail",
            "private_compiler_cache.py restore",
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
            "HULK_CODEGEN_CACHE_OUTPUT=",
            "SCCACHE_CACHE_SIZE=1536M",
            "sccache-v0.10.0-x86_64-pc-windows-msvc.zip",
            "6D8823B5C13E0DBA776D88C537229256ECB2F01A1D775B507FD141CB55D30578",
            "failed SHA-256 or size verification",
            "Select-Object -Skip 2",
            "skipped a redundant 1.5 GiB upload",
            "$env:GITHUB_RUN_ID",
            "$env:GITHUB_RUN_ATTEMPT",
        ):
            self.assertIn(required, job)
        self.assertNotIn("python ci/private_compiler_cache.py restore $compilerArchive $sccacheDir", job)
        self.assertNotIn("actions/cache@", job)
        self.assertIn("continue-on-error: true", job)
        self.assertIn("steps.restore_private_cache.outputs.restored == 'true'", job)
        self.assertIn("if: success() && steps.build_application.outcome == 'success' && steps.restore_private_cache.outcome == 'success'", job)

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
        for required in (
            "git diff --quiet HEAD -- native_port/src native_port/CMakeLists.txt native_port/incredible_hulk.toml",
            "artifacts/Hulk-NativePC-Vulkan.zip",
            "python ci/test_verify_hulk_release.py",
            "python ci/verify_hulk_release.py $runtimeZip",
            "Hulk-NativePC-Vulkan-PresentFix-$shortSha.zip",
            "--pc-ui-bank $rawUi --game-root $deliverGame",
            "--verify-final",
            "build_manifest.json",
            "game/DATA/INDEX.IND",
            "ZIP SHA256:",
        ):
            self.assertIn(required, job)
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

    def test_nativepc_final_game_payload_has_no_xex_and_uses_pinned_usa_index(self):
        locator = (ROOT / "native_port" / "src/assets_locator.cpp").read_text(encoding="utf-8")
        staging = (ROOT / "ci" / "stage_hulk_private_eor_pack.py").read_text(encoding="utf-8")
        build = (ROOT / "native_port" / "BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        self.assertIn("ContainsUsaIndex", locator)
        self.assertNotIn("default.xex", locator)
        self.assertIn("USA_INDEX_SHA256", staging)
        self.assertIn("FORBIDDEN_GAME_SUFFIXES", staging)
        self.assertNotIn("game/default.xex", staging)
        self.assertIn("$ForbiddenGameExtensions", build)
        self.assertIn("$ExpectedUsaIndexSha256", build)

    def test_nativepc_release_inventory_and_import_gate_reject_xenos_gpu(self):
        inventory = (ROOT / "ci" / "hulk_release_inventory.py").read_text(encoding="utf-8")
        verify = (ROOT / "ci" / "verify_hulk_release.py").read_text(encoding="utf-8")
        build = (ROOT / "native_port" / "BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        self.assertIn("return set(BASE_FILES)", inventory)
        self.assertIn("Independent NativePC still imports an SDK GPU plugin", verify)
        self.assertIn("if (-not $NativeXLink) { $RuntimeDlls += 'rexgpu-xenos.dll' }", build)
        self.assertNotIn("if (-not $EmbeddedGuestSync) { $RuntimeDlls += 'rexgpu-xenos.dll' }", build)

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
            "ci/eor_native_prefix_queue_test.cpp",
            "ci/eor_native_guest_signal_service_test.cpp",
            "ci/eor_runtime_pixel_image_test.cpp",
            "ci/test_hulk_xex_context_bridge.py",
            "ci/test_hulk_rectlist_gpu_preflight.py",
            "native_port/tests/xenos_cube_gamma_curve_test.cpp",
            "native_port/src/eor_diligent_*",
            "native_port/src/eor_runtime_pixel_image.*",
            "native_port/src/eor_native_frame_executor.*",
            "native_port/src/eor_xdk_*",
            "native_port/src/eor_usa_material_textures.*",
        ):
            self.assertIn(required, push)
        self.assertIn("default: native_port", text)
        self.assertIn("github.event_name == 'push'", text)
        self.assertNotIn("xbox_nativepc", text)
        self.assertNotIn("HulkXexNative.exe", text)
        self.assertNotIn("\n  build:", text)
        native = text.split("  native_port:", 1)[1].split("\n  pc2008_asi:", 1)[0]
        self.assertIn("github.event_name == 'push'", native)
        self.assertIn("inputs.target == 'native_port'", native)
        self.assertIn("hulk-native-port-windows", text)
        self.assertIn("cancel-in-progress: false", text)
        self.assertNotIn("-Avx2", text)
        native_cmake = (ROOT / "native_port/CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("add_executable(incredible_hulk", native_cmake)
        self.assertNotIn("HulkXexNative", text)
        # The original Windows PC ASI remains a separate opt-in project.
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

if __name__ == "__main__":
    unittest.main()
