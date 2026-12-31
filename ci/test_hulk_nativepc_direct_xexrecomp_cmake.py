#!/usr/bin/env python3
"""Protect the direct XEXRecomp QA candidate's real delayed-code DLL and CPU floor."""
from pathlib import Path
import tomllib
import unittest

ROOT=Path(__file__).resolve().parents[1]
CMAKE=ROOT/"native_port"/"recompiler"/"CMakeLists.txt"
BUILDER=ROOT/"ci"/"build_hulk_nativepc_direct.ps1"
PACKER=ROOT/"native_port"/"recompiler"/"tools"/"package_xexrecomp_qa.py"
WORKFLOW=ROOT/".github"/"workflows"/"hulk-free-windows.yml"


class DirectXexRecompBuildTests(unittest.TestCase):
    def test_static_guest_translation_is_linked_into_one_portable_executable(self):
        source=CMAKE.read_text(encoding="utf-8")
        start=source.index("add_xex_image(incredible_hulk default.xex")
        end=source.index("# Produce the exact USA function-import inventory",start)
        block=source[start:end]
        self.assertIn("if(NOT TARGET incredible_hulk)",block)
        self.assertIn("if(TARGET incredible_hulk_code)",block)
        self.assertIn("COMPILE_DEFINITIONS HULK_XEX_STATIC_BUILTIN",block)
        self.assertIn("-march=x86-64",block)
        self.assertNotIn("-march=x86-64-v2",block)
        self.assertIn("-mno-avx",block)
        self.assertIn("-mno-avx2",block)
        # The audit string is intentionally present inside string(FIND); only
        # an actual CMake command declaring the split DLL is forbidden.
        self.assertNotRegex(block, r"(?m)^\s*add_library\(\$\{target\}_code SHARED")
        self.assertIn(r'string(FIND "${HULK_PATCHED_XEXRECOMP_CMAKE}" "add_library(\${target}_code SHARED"',block)
        self.assertNotIn("target_compile_options(incredible_hulk_code",block)

    def test_builder_builds_only_the_static_guest_executable(self):
        builder=BUILDER.read_text(encoding="utf-8")
        self.assertIn("$buildTargets = @(",builder)
        self.assertIn("'incredible_hulk'",builder)
        self.assertIn("'hulk_xex_abi_tests'",builder)
        self.assertIn("'hulk_cloud_vulkan_pixel_test'",builder)
        self.assertIn("AllowXexRecompQaCandidate",builder)
        self.assertIn("$NativeHavokBuildDir",builder)
        self.assertIn("'-DHULK_NATIVE_CORE_ONLY=ON'",builder)
        self.assertIn("job_queue)_test$",builder)
        self.assertIn("$nativeHavokTargets",builder)
        self.assertIn("eor_native_havok_solver_export_test",builder)
        self.assertIn("[switch]$BuildOnly",builder)
        self.assertIn("if (-not $BuildOnly)",builder)
        self.assertIn("no ZIP was created or published because first Present is not verified",builder)
        targets_start=builder.index("$buildTargets = @(")
        targets_end=builder.index("$buildArguments",targets_start)
        xex_targets=builder[targets_start:targets_end]
        for name in (
            "eor_native_havok_heap_test",
            "eor_native_havok_backend_test",
            "eor_native_havok_packfile_image_test",
            "eor_native_havok_scheduler_test",
            "eor_native_havok_thread_memory_test",
            "eor_native_havok_worker_context_test",
            "eor_native_havok_solver_export_test",
            "eor_native_havok_job_queue_test",
        ):
            self.assertNotIn("'" + name + "'",xex_targets)
        self.assertIn("$buildArguments = @('--build',$BuildDir,'--target') + $buildTargets + @('--parallel','2')",builder)
        self.assertNotIn("'--target','incredible_hulk_code'",builder)
        self.assertNotIn("'--target','hulk_xex_scan'",builder)
        self.assertNotIn("'--target','xex_recomp'",builder)
        self.assertNotIn("'--target','recompile_incredible_hulk'",builder)
        self.assertIn("Static USA guest build unexpectedly emitted an incredible_hulk.dll sidecar.",builder)
        self.assertIn("eor_havok_native_finish_dispatch.cpp",builder)
        self.assertIn("eor_havok_native_job_pop_dispatch.cpp",builder)
        self.assertIn("eor_havok_native_dynamic_job_batch.cpp",builder)
        self.assertIn("eor_havok_solver_export.cpp",builder)
        self.assertIn("eor_havok_motion_accumulator.cpp",builder)

    def test_package_supports_required_split_game_code_dll_conditionally(self):
        package=PACKER.read_text(encoding="utf-8")
        builder=BUILDER.read_text(encoding="utf-8")
        self.assertIn('add("incredible_hulk.exe",exe)',package)
        self.assertIn('GAME_CODE_LINKAGES={"static_builtin","split_dll"}',package)
        self.assertIn('if game_code_linkage=="split_dll":',package)
        self.assertIn('add("incredible_hulk.dll",code_dll)',package)
        self.assertIn('audit_amd64_pe(code_dll.read_bytes())',package)
        self.assertIn("'--game-code-linkage','static_builtin'",builder)
        self.assertNotIn('"incredible_hulk.dll"',package.split("FORBIDDEN_NAMES=",1)[1].splitlines()[0])


    def test_cmake_capture_drains_child_stdout_and_stderr_outside_powershell_error_stream(self):
        builder=(ROOT/"ci"/"build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        for marker in (
            "[System.Diagnostics.ProcessStartInfo]::new()",
            "RedirectStandardOutput = $true",
            "RedirectStandardError = $true",
            "StandardOutput.ReadToEndAsync()",
            "StandardError.ReadToEndAsync()",
            "cmake-process-streams-captured",
            "Select-Object -First 1",
            "$cmakeExecutable = [string]$cmakeCommand.Path",
            "Test-Path -LiteralPath $cmakeExecutable -PathType Leaf",
            "cmake-executable-resolved",
        ):
            self.assertIn(marker,builder)
        process_helper=(ROOT/"ci"/"hulk_native_process_capture.ps1").read_text(encoding="utf-8")
        self.assertIn("ConvertTo-WindowsProcessArgument -Value ([string]$argument)",process_helper)
        self.assertNotIn("& cmake @cmakeArgs 2>&1",builder)
        self.assertNotIn("$cmakeCommand.Source",builder)

    def test_cmake_capture_splits_all_crlf_and_lf_output_lines(self):
        builder=BUILDER.read_text(encoding="utf-8")
        self.assertIn(r"[System.Text.RegularExpressions.Regex]::Split($cmakeStdout, '\r?\n')",builder)
        self.assertIn(r"[System.Text.RegularExpressions.Regex]::Split($cmakeStderr, '\r?\n')",builder)
        self.assertIn("[System.Collections.Generic.List[string]]::new()",builder)
        self.assertIn("$cmakeOutput.Add('[stdout] ' + $line)",builder)
        self.assertIn("$cmakeOutput.Add('[stderr] ' + $line)",builder)
        self.assertIn("preserved-lines=",builder)

    def test_cmake_child_process_uses_verified_runner_temp_working_directory(self):
        builder=BUILDER.read_text(encoding="utf-8")
        self.assertIn("Test-Path -LiteralPath $cmakeWorkingDirectory -PathType Container",builder)
        self.assertIn("$startInfo.WorkingDirectory = $cmakeWorkingDirectory",builder)
        self.assertIn("$cmakeWorkingDirectory = [string]$env:RUNNER_TEMP",builder)
        self.assertIn("cmake-launch-preflight executable-present=true working-directory-present=true",builder)
        self.assertIn("win32-error=",builder)
        self.assertIn("exception-type=",builder)

    def test_direct_builder_reports_diligent_and_cmake_failure_stages(self):
        builder=(ROOT/"ci"/"build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        for marker in (
            "[HULK/DIRECT-STAGE] diligent-checkout-verify-start",
            "[HULK/DIRECT-STAGE] diligent-checkout-verified",
            "[HULK/DIRECT-STAGE] cmake-configure-start",
            "[HULK/DIRECT-STAGE] cmake-configure-complete",
            "[HULK/DIRECT-STAGE] cmake-process-streams-captured",
            "DiligentCore recursive submodule status check failed",
            "Direct XEXRecomp CMake configure process could not be started or collected.",
            "[HULK/CMAKE-POWERSHELL]",
            "[HULK/CMAKE-OUTPUT]",
            "cmake-configure-failed exit=",
            "-Last 60",
        ):
            self.assertIn(marker,builder)
        self.assertNotIn("diligent-clone-start",builder)
        self.assertIn("[HULK/DIRECT-STAGE] command-start executable=",builder)
        self.assertIn("[HULK/DIRECT-STAGE] command-failed executable=",builder)
        self.assertIn("[HULK/DIRECT-STAGE] failure-output ",builder)
        self.assertEqual(builder.count("Invoke-CapturedNativeProcess -Executable $Executable"),2)
        self.assertIn("function Invoke-CheckedWithSafeDiagnostics",builder)
        self.assertIn(r"Traceback \(most recent call last\)",builder)
        self.assertIn("function ConvertTo-WindowsProcessArgument", (ROOT/"ci"/"hulk_native_process_capture.ps1").read_text(encoding="utf-8"))
        self.assertIn("$startInfo.Arguments = $encodedArguments -join ' '",builder)
        self.assertIn("2 * $backslashCount + 1", (ROOT/"ci"/"hulk_native_process_capture.ps1").read_text(encoding="utf-8"))
        self.assertNotIn(".ArgumentList",builder + (ROOT/"ci"/"hulk_native_process_capture.ps1").read_text(encoding="utf-8"))
        workflow = WORKFLOW.read_text(encoding="utf-8")
        candidate = workflow.split("  native_recomp_candidate:", 1)[1]
        self.assertIn("CMAKE-OUTPUT|CMAKE-POWERSHELL",workflow)
        self.assertIn("repository: DiligentGraphics/DiligentCore",candidate)
        self.assertIn("074060cfd1db73064d7a18cf40df86af6531520c",candidate)
        self.assertIn("submodules: recursive",candidate)
        self.assertIn("subst.exe R: $env:GITHUB_WORKSPACE",candidate)
        self.assertIn("R:\\hulk-diligent-core",candidate)
        self.assertIn("HULK_NATIVE_DILIGENT_SOURCE_DIR=$diligent",candidate)
        self.assertIn("diligent-short-drive-mapped",candidate)
        self.assertIn("$builderArguments = @(",candidate)
        self.assertIn("-BuildOnly",candidate)
        self.assertIn("Direct XEXRecomp QA build failed with exit code",candidate)
        self.assertLess(candidate.index("Map DiligentCore to a short workspace drive"),candidate.index("Configure Visual Studio x64 environment"))

    def test_failed_commands_keep_errors_separate_from_warning_noise_and_always_emit_tail(self):
        builder=BUILDER.read_text(encoding="utf-8")
        for marker in (
            "$failurePattern = '(?i)(FAILED:|CMake Error",
            "$failureMatches = @($output | Where-Object { [string]$_ -match $failurePattern })",
            "[HULK/NATIVE-COMPILE-FAILURE-MATCH]",
            "[HULK/NATIVE-COMPILE-TAIL]",
            "Select-Object -Last 80",
            "warning:.*(?:-Werror|treated as error)",
        ):
            self.assertIn(marker,builder)

    def test_actual_ninja_build_command_emits_msvc_errors_and_unconditional_failure_tail(self):
        builder=BUILDER.read_text(encoding="utf-8")
        block=builder.split("function Invoke-Checked {",1)[1].split(
            "function Invoke-CheckedWithSafeDiagnostics",1)[0]
        self.assertIn("$criticalPattern",block)
        self.assertIn("error\\s+[A-Z]\\d{4}",block)
        self.assertIn("LNK\\d{4}",block)
        self.assertIn("subcommand failed",block)
        self.assertIn("[HULK/DIRECT-STAGE] failure-diagnostics",block)
        self.assertIn("[HULK/DIRECT-STAGE] failure-tail",block)
        self.assertIn("Select-Object -Last 80",block)
        self.assertLess(block.index("$code = [int]$captured.ExitCode"),
                        block.index("if ($code -ne 0)"))
        self.assertIn("Invoke-Checked 'cmake' $buildArguments",builder)

    def test_generic_native_commands_capture_stderr_outside_powershell_error_stream(self):
        builder=(ROOT/"ci"/"build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        helper_path=ROOT/"ci"/"hulk_native_process_capture.ps1"
        helper=helper_path.read_text(encoding="utf-8")
        smoke=(ROOT/"ci"/"test_hulk_native_process_capture.ps1").read_text(encoding="utf-8")
        for marker in (
            "[System.Diagnostics.ProcessStartInfo]::new()",
            "RedirectStandardOutput = $true",
            "RedirectStandardError = $true",
            "ConvertTo-WindowsProcessArgument -Value ([string]$argument)",
            "StandardOutput.ReadToEndAsync()",
            "StandardError.ReadToEndAsync()",
            "$process.WaitForExit()",
            "$process.ExitCode",
            "$output.Add('[stdout] ' + $line)",
            "$output.Add('[stderr] ' + $line)",
        ):
            self.assertIn(marker,helper)
        self.assertIn("hulk_native_process_capture.ps1",builder)
        self.assertEqual(builder.count("Invoke-CapturedNativeProcess -Executable $Executable"),2)
        self.assertNotIn("& $Executable @Arguments 2>&1",builder)
        self.assertNotIn("$LASTEXITCODE",helper)
        self.assertIn("stderr records can interrupt array capture",builder)
        self.assertIn("Windows PowerShell 5.1",builder)
        self.assertIn("12000",smoke)
        self.assertIn("sys.exit(7)",smoke)

    def test_windows_release_has_host_validation_and_pushable_game_candidate(self):
        workflow=WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:",workflow)
        self.assertIn("  native_host:",workflow)
        self.assertIn("  native_recomp_candidate:",workflow)
        self.assertIn("default: native_host",workflow)
        self.assertIn("github.event_name == 'push'",workflow)
        self.assertIn("Package zero-Xbox host outputs",workflow)
        self.assertIn("--output-on-failure",workflow)
        pc2008=(ROOT/".github"/"workflows"/"hulk-pc2008-bridge.yml").read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:",pc2008)

    def test_candidate_failure_logs_preserve_exact_nativepc_and_havok_ctest_names(self):
        builder=BUILDER.read_text(encoding="utf-8")
        for marker in (
            "function Write-SafeNativePcSessionCtestFailures",
            "eor_native_pc_game_runtime_link_test",
            "eor_native_pc_original_arc_runtime_test",
            "eor_native_pc_archive_source_test",
            "eor_native_dataset_reference_resolver_test",
            "eor_native_pc_texture_source_test",
            "eor_native_scene_submission_test",
            "eor_native_world_stream_test",
            "eor_native_havok_worker_context_test",
            "[HULK/NATIVEPC-CTEST-FAIL] failed-test=",
            "[HULK/CTEST-FAIL] failed-test=",
            "Testing/Temporary/LastTest.log",
            "[HULK/CTEST-DIAGNOSTIC] ",
        ):
            self.assertIn(marker,builder)
        self.assertIn(r"$line -match '^\s*\d+\s*:\s*([A-Za-z0-9_]+)\s*$'",builder)
        image_test=(ROOT/"ci"/"eor_native_havok_packfile_image_test.cpp").read_text(encoding="utf-8")
        self.assertIn("[HULK/HAVOK-IMAGE-ASSERT]",image_test)
        self.assertIn("[HULK/HAVOK-IMAGE-EXCEPTION]",image_test)
        self.assertEqual(builder.count("Write-Host '[HULK/DIRECT-STAGE] entered-builder'"),1)
        self.assertEqual(builder.count("Write-Host '[HULK/NATIVEPC-SESSION] configure original-ARC + AOT + Vulkan host graph'"),1)
        workflow=WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("NATIVEPC-CTEST-FAIL|CTEST-FAIL|XEX-CTEST-FAIL",workflow)

    def test_candidate_workflow_runs_this_contract_before_private_download(self):
        workflow=WORKFLOW.read_text(encoding="utf-8")
        candidate=workflow.split("  native_recomp_candidate:",1)[1]
        self.assertIn("ci/test_hulk_nativepc_direct_xexrecomp_cmake.py",candidate)
        test_call=candidate.index("ci/test_hulk_nativepc_direct_xexrecomp_cmake.py")
        smoke_call=candidate.index("ci/test_hulk_native_process_capture.ps1")
        download=candidate.index("Download and authenticate original USA XEX")
        self.assertLess(test_call,smoke_call)
        self.assertLess(smoke_call,download)


    def test_candidate_workflow_authenticates_and_crosswalks_project_gamma_decompilation(self):
        workflow=WORKFLOW.read_text(encoding="utf-8")
        candidate=workflow.split("  native_recomp_candidate:",1)[1]
        self.assertIn("workflow_dispatch:",workflow)
        self.assertIn("hulk2008-x360-decomp-2026-12-28.zip",candidate)
        self.assertIn("https://github.com/GenryTheFox0/Project-Gamma/releases/download/v1.0.0/",candidate)
        self.assertIn("96379f47ee2c9f8926ac22f3b29e9e13d7c5436d4a4362139c3408890558aec6",candidate)
        self.assertIn("ci/test_import_gamma_decomp_archive.py",candidate)
        self.assertIn("ci/test_crosswalk_gamma_decomp.py",candidate)
        self.assertIn("ci/test_verify_gamma_stub_targets.py",candidate)
        self.assertIn("ci/import_gamma_decomp_archive.py $archive",candidate)
        self.assertIn("ci/crosswalk_gamma_decomp.py $archive --root $env:GITHUB_WORKSPACE",candidate)
        gamma=candidate.index("Verify Project GAMMA decompilation metadata and NativePC address crosswalk")
        xex=candidate.index("Download and authenticate original USA XEX")
        eor=candidate.index("Authenticate private EoR banks and PC UI bank")
        self.assertLess(xex,gamma)
        self.assertLess(gamma,eor)
        gamma_step=candidate[gamma:eor]
        self.assertNotIn("addresses.bin",gamma_step)
        self.assertIn("Get-FileHash -LiteralPath $archive -Algorithm SHA256",gamma_step)
        self.assertIn("ci/test_restore_usa_mapped_image.py",gamma_step)
        self.assertIn("ci/restore_usa_mapped_image.py $xex $mapped",gamma_step)
        self.assertIn("ci/verify_gamma_stub_targets.py $archive --mapped-image $mapped",gamma_step)
        self.assertIn("cryptography>=44,<48",gamma_step)
        self.assertIn("Remove-Item -LiteralPath $mapped -Force",gamma_step)



    def test_usa_class_catalog_is_generated_and_integrated(self):
        builder=BUILDER.read_text(encoding="utf-8")
        cmake=(ROOT/"native_port"/"CMakeLists.txt").read_text(encoding="utf-8")
        header=(ROOT/"native_port"/"src"/"eor_native_pc_original_arc_game_runtime.h").read_text(encoding="utf-8")
        impl=(ROOT/"native_port"/"src"/"eor_native_pc_original_arc_game_runtime.cpp").read_text(encoding="utf-8")
        generator=(ROOT/"ci"/"generate_usa_native_class_catalog.py").read_text(encoding="utf-8")
        self.assertIn("ci/generate_usa_native_class_catalog.py",builder)
        self.assertIn("eor_native_original_class_catalog_data.inc",builder)
        self.assertIn("PointerToRawData",generator)
        self.assertIn("TARGET=0x826CEFC0",generator)
        self.assertIn("COUNT=715",generator)
        self.assertIn("src/eor_original_class_catalog.cpp",cmake)
        self.assertIn("eor_native_original_class_catalog_test",cmake)
        self.assertIn("OriginalClasses() const",header)
        self.assertIn("NativeOriginalArcGameRuntime::OriginalClasses() const",impl)

    def test_tu1_water_origin_hook_seeds_its_verified_usa_function_owner(self):
        config=tomllib.loads((ROOT/"native_port"/"recompiler"/"config"/"game.toml").read_text(encoding="utf-8"))
        functions={entry["at"] for entry in config.get("function",[])}
        water_hooks=[entry for entry in config.get("hook",[]) if entry.get("call")=="HulkTUWaterOrigin"]
        self.assertEqual(len(water_hooks),1)
        self.assertEqual(water_hooks[0]["at"],0x8228D7A8)
        self.assertIn(0x8228D760,functions)
        patch=(ROOT/"ci"/"patch_hulk_tu1_water_origin.py").read_text(encoding="utf-8")
        self.assertIn("OWNER = 0x8228D760",patch)
        self.assertIn("0x8228D7A8: 'stfs f11,220(r31)'",patch)
        self.assertIn("0x8228D7AC: 'lfs f11,88(r11)'",patch)

    def test_direct_xexrecomp_path_bypasses_legacy_rexglue_target(self):
        direct=(ROOT/"native_port"/"recompiler"/"CMakeLists.txt").read_text(encoding="utf-8")
        parent=(ROOT/"native_port"/"CMakeLists.txt").read_text(encoding="utf-8")
        builder=BUILDER.read_text(encoding="utf-8")

        # The active Windows builder configures the separate TGP482 project,
        # pins its exact revision, and selects the direct XEXRecomp runtime.
        self.assertIn("Join-Path $RepoRoot 'native_port/recompiler'",builder)
        self.assertIn("'-S',$XexProject",builder)
        self.assertIn("set(HULK_XEX_SDK_REV f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e)",direct)
        self.assertIn("GIT_REPOSITORY https://github.com/TGP482/Xbox360XEXRecomp.git",direct)
        self.assertIn("GIT_TAG ${HULK_XEX_SDK_REV}",direct)
        self.assertIn("set(HULK_NATIVE_EOR_VULKAN_ONLY ON CACHE BOOL",direct)
        self.assertIn('add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/.."',direct)

        # The parent project's direct Vulkan-only branch returns before the
        # guarded legacy ReXGlue executable section is even evaluated.
        direct_branch=parent.index("if(HULK_NATIVE_EOR_VULKAN_ONLY)")
        legacy_guard=parent.index("option(HULK_ENABLE_TRANSITIONAL_REX_RUNTIME",direct_branch)
        direct_return=parent.index("return()",direct_branch,legacy_guard)
        legacy_include=parent.index("include(generated/rexglue.cmake)",legacy_guard)
        self.assertLess(direct_branch,direct_return)
        self.assertLess(direct_return,legacy_guard)
        self.assertLess(legacy_guard,legacy_include)
        self.assertIn("if(NOT HULK_ENABLE_TRANSITIONAL_REX_RUNTIME)",parent[legacy_guard:legacy_include])
        self.assertNotIn("set(HULK_ENABLE_TRANSITIONAL_REX_RUNTIME ON",direct)


    def test_candidate_workflow_runs_this_contract_before_private_download(self):
        workflow=WORKFLOW.read_text(encoding="utf-8")
        candidate=workflow.split("  native_recomp_candidate:",1)[1]
        self.assertIn("ci/test_hulk_nativepc_direct_xexrecomp_cmake.py",candidate)
        test_call=candidate.index("ci/test_hulk_nativepc_direct_xexrecomp_cmake.py")
        smoke_call=candidate.index("ci/test_hulk_native_process_capture.ps1")
        download=candidate.index("Download and authenticate original USA XEX")
        self.assertLess(test_call,smoke_call)
        self.assertLess(smoke_call,download)


    def test_candidate_workflow_authenticates_and_crosswalks_project_gamma_decompilation(self):
        workflow=WORKFLOW.read_text(encoding="utf-8")
        candidate=workflow.split("  native_recomp_candidate:",1)[1]
        self.assertIn("workflow_dispatch:",workflow)
        self.assertIn("hulk2008-x360-decomp-2026-12-28.zip",candidate)
        self.assertIn("https://github.com/GenryTheFox0/Project-Gamma/releases/download/v1.0.0/",candidate)
        self.assertIn("96379f47ee2c9f8926ac22f3b29e9e13d7c5436d4a4362139c3408890558aec6",candidate)
        self.assertIn("ci/test_import_gamma_decomp_archive.py",candidate)
        self.assertIn("ci/test_crosswalk_gamma_decomp.py",candidate)
        self.assertIn("ci/test_verify_gamma_stub_targets.py",candidate)
        self.assertIn("ci/import_gamma_decomp_archive.py $archive",candidate)
        self.assertIn("ci/crosswalk_gamma_decomp.py $archive --root $env:GITHUB_WORKSPACE",candidate)
        gamma=candidate.index("Verify Project GAMMA decompilation metadata and NativePC address crosswalk")
        xex=candidate.index("Download and authenticate original USA XEX")
        eor=candidate.index("Authenticate private EoR banks and PC UI bank")
        self.assertLess(xex,gamma)
        self.assertLess(gamma,eor)
        gamma_step=candidate[gamma:eor]
        self.assertNotIn("addresses.bin",gamma_step)
        self.assertIn("Get-FileHash -LiteralPath $archive -Algorithm SHA256",gamma_step)
        self.assertIn("ci/test_restore_usa_mapped_image.py",gamma_step)
        self.assertIn("ci/restore_usa_mapped_image.py $xex $mapped",gamma_step)
        self.assertIn("ci/verify_gamma_stub_targets.py $archive --mapped-image $mapped",gamma_step)
        self.assertIn("cryptography>=44,<48",gamma_step)
        self.assertIn("Remove-Item -LiteralPath $mapped -Force",gamma_step)



    def test_usa_class_catalog_is_generated_and_integrated(self):
        builder=BUILDER.read_text(encoding="utf-8")
        cmake=(ROOT/"native_port"/"CMakeLists.txt").read_text(encoding="utf-8")
        header=(ROOT/"native_port"/"src"/"eor_native_pc_original_arc_game_runtime.h").read_text(encoding="utf-8")
        impl=(ROOT/"native_port"/"src"/"eor_native_pc_original_arc_game_runtime.cpp").read_text(encoding="utf-8")
        generator=(ROOT/"ci"/"generate_usa_native_class_catalog.py").read_text(encoding="utf-8")
        self.assertIn("ci/generate_usa_native_class_catalog.py",builder)
        self.assertIn("eor_native_original_class_catalog_data.inc",builder)
        self.assertIn("PointerToRawData",generator)
        self.assertIn("TARGET=0x826CEFC0",generator)
        self.assertIn("COUNT=715",generator)
        self.assertIn("src/eor_original_class_catalog.cpp",cmake)
        self.assertIn("eor_native_original_class_catalog_test",cmake)
        self.assertIn("OriginalClasses() const",header)
        self.assertIn("NativeOriginalArcGameRuntime::OriginalClasses() const",impl)

    def test_direct_xexrecomp_path_bypasses_legacy_rexglue_target(self):
        direct=(ROOT/"native_port"/"recompiler"/"CMakeLists.txt").read_text(encoding="utf-8")
        parent=(ROOT/"native_port"/"CMakeLists.txt").read_text(encoding="utf-8")
        builder=BUILDER.read_text(encoding="utf-8")

        # The active Windows builder configures the separate TGP482 project,
        # pins its exact revision, and selects the direct XEXRecomp runtime.
        self.assertIn("Join-Path $RepoRoot 'native_port/recompiler'",builder)
        self.assertIn("'-S',$XexProject",builder)
        self.assertIn("set(HULK_XEX_SDK_REV f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e)",direct)
        self.assertIn("GIT_REPOSITORY https://github.com/TGP482/Xbox360XEXRecomp.git",direct)
        self.assertIn("GIT_TAG ${HULK_XEX_SDK_REV}",direct)
        self.assertIn("set(HULK_NATIVE_EOR_VULKAN_ONLY ON CACHE BOOL",direct)
        self.assertIn('add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/.."',direct)

        # The parent project's direct Vulkan-only branch returns before the
        # guarded legacy ReXGlue executable section is even evaluated.
        direct_branch=parent.index("if(HULK_NATIVE_EOR_VULKAN_ONLY)")
        legacy_guard=parent.index("option(HULK_ENABLE_TRANSITIONAL_REX_RUNTIME",direct_branch)
        direct_return=parent.index("return()",direct_branch,legacy_guard)
        legacy_include=parent.index("include(generated/rexglue.cmake)",legacy_guard)
        self.assertLess(direct_branch,direct_return)
        self.assertLess(direct_return,legacy_guard)
        self.assertLess(legacy_guard,legacy_include)
        self.assertIn("if(NOT HULK_ENABLE_TRANSITIONAL_REX_RUNTIME)",parent[legacy_guard:legacy_include])
        self.assertNotIn("set(HULK_ENABLE_TRANSITIONAL_REX_RUNTIME ON",direct)


if __name__=="__main__":
    unittest.main(verbosity=2)
,",builder)
        self.assertIn("$nativeHavokTargets",builder)
        self.assertIn("eor_native_havok_solver_export_test",builder)
        self.assertIn("[switch]$BuildOnly",builder)
        self.assertIn("if (-not $BuildOnly)",builder)
        self.assertIn("no ZIP was created or published because first Present is not verified",builder)
        targets_start=builder.index("$buildTargets = @(")
        targets_end=builder.index("$buildArguments",targets_start)
        xex_targets=builder[targets_start:targets_end]
        for name in (
            "eor_native_havok_heap_test",
            "eor_native_havok_backend_test",
            "eor_native_havok_packfile_image_test",
            "eor_native_havok_scheduler_test",
            "eor_native_havok_thread_memory_test",
            "eor_native_havok_worker_context_test",
            "eor_native_havok_solver_export_test",
            "eor_native_havok_job_queue_test",
        ):
            self.assertNotIn("'" + name + "'",xex_targets)
        self.assertIn("$buildArguments = @('--build',$BuildDir,'--target') + $buildTargets + @('--parallel','2')",builder)
        self.assertNotIn("'--target','incredible_hulk_code'",builder)
        self.assertNotIn("'--target','hulk_xex_scan'",builder)
        self.assertNotIn("'--target','xex_recomp'",builder)
        self.assertNotIn("'--target','recompile_incredible_hulk'",builder)
        self.assertIn("Static USA guest build unexpectedly emitted an incredible_hulk.dll sidecar.",builder)
        self.assertIn("eor_havok_native_finish_dispatch.cpp",builder)
        self.assertIn("eor_havok_native_job_pop_dispatch.cpp",builder)
        self.assertIn("eor_havok_native_dynamic_job_batch.cpp",builder)
        self.assertIn("eor_havok_solver_export.cpp",builder)
        self.assertIn("eor_havok_motion_accumulator.cpp",builder)

    def test_package_supports_required_split_game_code_dll_conditionally(self):
        package=PACKER.read_text(encoding="utf-8")
        builder=BUILDER.read_text(encoding="utf-8")
        self.assertIn('add("incredible_hulk.exe",exe)',package)
        self.assertIn('GAME_CODE_LINKAGES={"static_builtin","split_dll"}',package)
        self.assertIn('if game_code_linkage=="split_dll":',package)
        self.assertIn('add("incredible_hulk.dll",code_dll)',package)
        self.assertIn('audit_amd64_pe(code_dll.read_bytes())',package)
        self.assertIn("'--game-code-linkage','static_builtin'",builder)
        self.assertNotIn('"incredible_hulk.dll"',package.split("FORBIDDEN_NAMES=",1)[1].splitlines()[0])


    def test_cmake_capture_drains_child_stdout_and_stderr_outside_powershell_error_stream(self):
        builder=(ROOT/"ci"/"build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        for marker in (
            "[System.Diagnostics.ProcessStartInfo]::new()",
            "RedirectStandardOutput = $true",
            "RedirectStandardError = $true",
            "StandardOutput.ReadToEndAsync()",
            "StandardError.ReadToEndAsync()",
            "cmake-process-streams-captured",
            "Select-Object -First 1",
            "$cmakeExecutable = [string]$cmakeCommand.Path",
            "Test-Path -LiteralPath $cmakeExecutable -PathType Leaf",
            "cmake-executable-resolved",
        ):
            self.assertIn(marker,builder)
        process_helper=(ROOT/"ci"/"hulk_native_process_capture.ps1").read_text(encoding="utf-8")
        self.assertIn("ConvertTo-WindowsProcessArgument -Value ([string]$argument)",process_helper)
        self.assertNotIn("& cmake @cmakeArgs 2>&1",builder)
        self.assertNotIn("$cmakeCommand.Source",builder)

    def test_cmake_capture_splits_all_crlf_and_lf_output_lines(self):
        builder=BUILDER.read_text(encoding="utf-8")
        self.assertIn(r"[System.Text.RegularExpressions.Regex]::Split($cmakeStdout, '\r?\n')",builder)
        self.assertIn(r"[System.Text.RegularExpressions.Regex]::Split($cmakeStderr, '\r?\n')",builder)
        self.assertIn("[System.Collections.Generic.List[string]]::new()",builder)
        self.assertIn("$cmakeOutput.Add('[stdout] ' + $line)",builder)
        self.assertIn("$cmakeOutput.Add('[stderr] ' + $line)",builder)
        self.assertIn("preserved-lines=",builder)

    def test_cmake_child_process_uses_verified_runner_temp_working_directory(self):
        builder=BUILDER.read_text(encoding="utf-8")
        self.assertIn("Test-Path -LiteralPath $cmakeWorkingDirectory -PathType Container",builder)
        self.assertIn("$startInfo.WorkingDirectory = $cmakeWorkingDirectory",builder)
        self.assertIn("$cmakeWorkingDirectory = [string]$env:RUNNER_TEMP",builder)
        self.assertIn("cmake-launch-preflight executable-present=true working-directory-present=true",builder)
        self.assertIn("win32-error=",builder)
        self.assertIn("exception-type=",builder)

    def test_direct_builder_reports_diligent_and_cmake_failure_stages(self):
        builder=(ROOT/"ci"/"build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        for marker in (
            "[HULK/DIRECT-STAGE] diligent-checkout-verify-start",
            "[HULK/DIRECT-STAGE] diligent-checkout-verified",
            "[HULK/DIRECT-STAGE] cmake-configure-start",
            "[HULK/DIRECT-STAGE] cmake-configure-complete",
            "[HULK/DIRECT-STAGE] cmake-process-streams-captured",
            "DiligentCore recursive submodule status check failed",
            "Direct XEXRecomp CMake configure process could not be started or collected.",
            "[HULK/CMAKE-POWERSHELL]",
            "[HULK/CMAKE-OUTPUT]",
            "cmake-configure-failed exit=",
            "-Last 60",
        ):
            self.assertIn(marker,builder)
        self.assertNotIn("diligent-clone-start",builder)
        self.assertIn("[HULK/DIRECT-STAGE] command-start executable=",builder)
        self.assertIn("[HULK/DIRECT-STAGE] command-failed executable=",builder)
        self.assertIn("[HULK/DIRECT-STAGE] failure-output ",builder)
        self.assertEqual(builder.count("Invoke-CapturedNativeProcess -Executable $Executable"),2)
        self.assertIn("function Invoke-CheckedWithSafeDiagnostics",builder)
        self.assertIn(r"Traceback \(most recent call last\)",builder)
        self.assertIn("function ConvertTo-WindowsProcessArgument", (ROOT/"ci"/"hulk_native_process_capture.ps1").read_text(encoding="utf-8"))
        self.assertIn("$startInfo.Arguments = $encodedArguments -join ' '",builder)
        self.assertIn("2 * $backslashCount + 1", (ROOT/"ci"/"hulk_native_process_capture.ps1").read_text(encoding="utf-8"))
        self.assertNotIn(".ArgumentList",builder + (ROOT/"ci"/"hulk_native_process_capture.ps1").read_text(encoding="utf-8"))
        workflow = WORKFLOW.read_text(encoding="utf-8")
        candidate = workflow.split("  native_recomp_candidate:", 1)[1]
        self.assertIn("CMAKE-OUTPUT|CMAKE-POWERSHELL",workflow)
        self.assertIn("repository: DiligentGraphics/DiligentCore",candidate)
        self.assertIn("074060cfd1db73064d7a18cf40df86af6531520c",candidate)
        self.assertIn("submodules: recursive",candidate)
        self.assertIn("subst.exe R: $env:GITHUB_WORKSPACE",candidate)
        self.assertIn("R:\\hulk-diligent-core",candidate)
        self.assertIn("HULK_NATIVE_DILIGENT_SOURCE_DIR=$diligent",candidate)
        self.assertIn("diligent-short-drive-mapped",candidate)
        self.assertIn("$builderArguments = @(",candidate)
        self.assertIn("-BuildOnly",candidate)
        self.assertIn("Direct XEXRecomp QA build failed with exit code",candidate)
        self.assertLess(candidate.index("Map DiligentCore to a short workspace drive"),candidate.index("Configure Visual Studio x64 environment"))

    def test_failed_commands_keep_errors_separate_from_warning_noise_and_always_emit_tail(self):
        builder=BUILDER.read_text(encoding="utf-8")
        for marker in (
            "$failurePattern = '(?i)(FAILED:|CMake Error",
            "$failureMatches = @($output | Where-Object { [string]$_ -match $failurePattern })",
            "[HULK/NATIVE-COMPILE-FAILURE-MATCH]",
            "[HULK/NATIVE-COMPILE-TAIL]",
            "Select-Object -Last 80",
            "warning:.*(?:-Werror|treated as error)",
        ):
            self.assertIn(marker,builder)

    def test_actual_ninja_build_command_emits_msvc_errors_and_unconditional_failure_tail(self):
        builder=BUILDER.read_text(encoding="utf-8")
        block=builder.split("function Invoke-Checked {",1)[1].split(
            "function Invoke-CheckedWithSafeDiagnostics",1)[0]
        self.assertIn("$criticalPattern",block)
        self.assertIn("error\\s+[A-Z]\\d{4}",block)
        self.assertIn("LNK\\d{4}",block)
        self.assertIn("subcommand failed",block)
        self.assertIn("[HULK/DIRECT-STAGE] failure-diagnostics",block)
        self.assertIn("[HULK/DIRECT-STAGE] failure-tail",block)
        self.assertIn("Select-Object -Last 80",block)
        self.assertLess(block.index("$code = [int]$captured.ExitCode"),
                        block.index("if ($code -ne 0)"))
        self.assertIn("Invoke-Checked 'cmake' $buildArguments",builder)

    def test_generic_native_commands_capture_stderr_outside_powershell_error_stream(self):
        builder=(ROOT/"ci"/"build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        helper_path=ROOT/"ci"/"hulk_native_process_capture.ps1"
        helper=helper_path.read_text(encoding="utf-8")
        smoke=(ROOT/"ci"/"test_hulk_native_process_capture.ps1").read_text(encoding="utf-8")
        for marker in (
            "[System.Diagnostics.ProcessStartInfo]::new()",
            "RedirectStandardOutput = $true",
            "RedirectStandardError = $true",
            "ConvertTo-WindowsProcessArgument -Value ([string]$argument)",
            "StandardOutput.ReadToEndAsync()",
            "StandardError.ReadToEndAsync()",
            "$process.WaitForExit()",
            "$process.ExitCode",
            "$output.Add('[stdout] ' + $line)",
            "$output.Add('[stderr] ' + $line)",
        ):
            self.assertIn(marker,helper)
        self.assertIn("hulk_native_process_capture.ps1",builder)
        self.assertEqual(builder.count("Invoke-CapturedNativeProcess -Executable $Executable"),2)
        self.assertNotIn("& $Executable @Arguments 2>&1",builder)
        self.assertNotIn("$LASTEXITCODE",helper)
        self.assertIn("stderr records can interrupt array capture",builder)
        self.assertIn("Windows PowerShell 5.1",builder)
        self.assertIn("12000",smoke)
        self.assertIn("sys.exit(7)",smoke)

    def test_windows_release_has_host_validation_and_pushable_game_candidate(self):
        workflow=WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:",workflow)
        self.assertIn("  native_host:",workflow)
        self.assertIn("  native_recomp_candidate:",workflow)
        self.assertIn("default: native_host",workflow)
        self.assertIn("github.event_name == 'push'",workflow)
        self.assertIn("Package zero-Xbox host outputs",workflow)
        self.assertIn("--output-on-failure",workflow)
        pc2008=(ROOT/".github"/"workflows"/"hulk-pc2008-bridge.yml").read_text(encoding="utf-8")
        self.assertIn("workflow_dispatch:",pc2008)

    def test_candidate_failure_logs_preserve_exact_nativepc_and_havok_ctest_names(self):
        builder=BUILDER.read_text(encoding="utf-8")
        for marker in (
            "function Write-SafeNativePcSessionCtestFailures",
            "eor_native_pc_game_runtime_link_test",
            "eor_native_pc_original_arc_runtime_test",
            "eor_native_pc_archive_source_test",
            "eor_native_dataset_reference_resolver_test",
            "eor_native_pc_texture_source_test",
            "eor_native_scene_submission_test",
            "eor_native_world_stream_test",
            "eor_native_havok_worker_context_test",
            "[HULK/NATIVEPC-CTEST-FAIL] failed-test=",
            "[HULK/CTEST-FAIL] failed-test=",
            "Testing/Temporary/LastTest.log",
            "[HULK/CTEST-DIAGNOSTIC] ",
        ):
            self.assertIn(marker,builder)
        self.assertIn(r"$line -match '^\s*\d+\s*:\s*([A-Za-z0-9_]+)\s*$'",builder)
        image_test=(ROOT/"ci"/"eor_native_havok_packfile_image_test.cpp").read_text(encoding="utf-8")
        self.assertIn("[HULK/HAVOK-IMAGE-ASSERT]",image_test)
        self.assertIn("[HULK/HAVOK-IMAGE-EXCEPTION]",image_test)
        self.assertEqual(builder.count("Write-Host '[HULK/DIRECT-STAGE] entered-builder'"),1)
        self.assertEqual(builder.count("Write-Host '[HULK/NATIVEPC-SESSION] configure original-ARC + AOT + Vulkan host graph'"),1)
        workflow=WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("NATIVEPC-CTEST-FAIL|CTEST-FAIL|XEX-CTEST-FAIL",workflow)

    def test_candidate_workflow_runs_this_contract_before_private_download(self):
        workflow=WORKFLOW.read_text(encoding="utf-8")
        candidate=workflow.split("  native_recomp_candidate:",1)[1]
        self.assertIn("ci/test_hulk_nativepc_direct_xexrecomp_cmake.py",candidate)
        test_call=candidate.index("ci/test_hulk_nativepc_direct_xexrecomp_cmake.py")
        smoke_call=candidate.index("ci/test_hulk_native_process_capture.ps1")
        download=candidate.index("Download and authenticate original USA XEX")
        self.assertLess(test_call,smoke_call)
        self.assertLess(smoke_call,download)


    def test_candidate_workflow_authenticates_and_crosswalks_project_gamma_decompilation(self):
        workflow=WORKFLOW.read_text(encoding="utf-8")
        candidate=workflow.split("  native_recomp_candidate:",1)[1]
        self.assertIn("workflow_dispatch:",workflow)
        self.assertIn("hulk2008-x360-decomp-2026-12-28.zip",candidate)
        self.assertIn("https://github.com/GenryTheFox0/Project-Gamma/releases/download/v1.0.0/",candidate)
        self.assertIn("96379f47ee2c9f8926ac22f3b29e9e13d7c5436d4a4362139c3408890558aec6",candidate)
        self.assertIn("ci/test_import_gamma_decomp_archive.py",candidate)
        self.assertIn("ci/test_crosswalk_gamma_decomp.py",candidate)
        self.assertIn("ci/test_verify_gamma_stub_targets.py",candidate)
        self.assertIn("ci/import_gamma_decomp_archive.py $archive",candidate)
        self.assertIn("ci/crosswalk_gamma_decomp.py $archive --root $env:GITHUB_WORKSPACE",candidate)
        gamma=candidate.index("Verify Project GAMMA decompilation metadata and NativePC address crosswalk")
        xex=candidate.index("Download and authenticate original USA XEX")
        eor=candidate.index("Authenticate private EoR banks and PC UI bank")
        self.assertLess(xex,gamma)
        self.assertLess(gamma,eor)
        gamma_step=candidate[gamma:eor]
        self.assertNotIn("addresses.bin",gamma_step)
        self.assertIn("Get-FileHash -LiteralPath $archive -Algorithm SHA256",gamma_step)
        self.assertIn("ci/test_restore_usa_mapped_image.py",gamma_step)
        self.assertIn("ci/restore_usa_mapped_image.py $xex $mapped",gamma_step)
        self.assertIn("ci/verify_gamma_stub_targets.py $archive --mapped-image $mapped",gamma_step)
        self.assertIn("cryptography>=44,<48",gamma_step)
        self.assertIn("Remove-Item -LiteralPath $mapped -Force",gamma_step)



    def test_usa_class_catalog_is_generated_and_integrated(self):
        builder=BUILDER.read_text(encoding="utf-8")
        cmake=(ROOT/"native_port"/"CMakeLists.txt").read_text(encoding="utf-8")
        header=(ROOT/"native_port"/"src"/"eor_native_pc_original_arc_game_runtime.h").read_text(encoding="utf-8")
        impl=(ROOT/"native_port"/"src"/"eor_native_pc_original_arc_game_runtime.cpp").read_text(encoding="utf-8")
        generator=(ROOT/"ci"/"generate_usa_native_class_catalog.py").read_text(encoding="utf-8")
        self.assertIn("ci/generate_usa_native_class_catalog.py",builder)
        self.assertIn("eor_native_original_class_catalog_data.inc",builder)
        self.assertIn("PointerToRawData",generator)
        self.assertIn("TARGET=0x826CEFC0",generator)
        self.assertIn("COUNT=715",generator)
        self.assertIn("src/eor_original_class_catalog.cpp",cmake)
        self.assertIn("eor_native_original_class_catalog_test",cmake)
        self.assertIn("OriginalClasses() const",header)
        self.assertIn("NativeOriginalArcGameRuntime::OriginalClasses() const",impl)

    def test_tu1_water_origin_hook_seeds_its_verified_usa_function_owner(self):
        config=tomllib.loads((ROOT/"native_port"/"recompiler"/"config"/"game.toml").read_text(encoding="utf-8"))
        functions={entry["at"] for entry in config.get("function",[])}
        water_hooks=[entry for entry in config.get("hook",[]) if entry.get("call")=="HulkTUWaterOrigin"]
        self.assertEqual(len(water_hooks),1)
        self.assertEqual(water_hooks[0]["at"],0x822991A8)
        self.assertIn(0x82299160,functions)
        patch=(ROOT/"ci"/"patch_hulk_tu1_water_origin.py").read_text(encoding="utf-8")
        self.assertIn("OWNER = 0x8228D760",patch)
        self.assertIn("0x8228D7A8: 'stfs f11,220(r31)'",patch)
        self.assertIn("0x8228D7AC: 'lfs f11,88(r11)'",patch)

    def test_direct_xexrecomp_path_bypasses_legacy_rexglue_target(self):
        direct=(ROOT/"native_port"/"recompiler"/"CMakeLists.txt").read_text(encoding="utf-8")
        parent=(ROOT/"native_port"/"CMakeLists.txt").read_text(encoding="utf-8")
        builder=BUILDER.read_text(encoding="utf-8")

        # The active Windows builder configures the separate TGP482 project,
        # pins its exact revision, and selects the direct XEXRecomp runtime.
        self.assertIn("Join-Path $RepoRoot 'native_port/recompiler'",builder)
        self.assertIn("'-S',$XexProject",builder)
        self.assertIn("set(HULK_XEX_SDK_REV f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e)",direct)
        self.assertIn("GIT_REPOSITORY https://github.com/TGP482/Xbox360XEXRecomp.git",direct)
        self.assertIn("GIT_TAG ${HULK_XEX_SDK_REV}",direct)
        self.assertIn("set(HULK_NATIVE_EOR_VULKAN_ONLY ON CACHE BOOL",direct)
        self.assertIn('add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/.."',direct)

        # The parent project's direct Vulkan-only branch returns before the
        # guarded legacy ReXGlue executable section is even evaluated.
        direct_branch=parent.index("if(HULK_NATIVE_EOR_VULKAN_ONLY)")
        legacy_guard=parent.index("option(HULK_ENABLE_TRANSITIONAL_REX_RUNTIME",direct_branch)
        direct_return=parent.index("return()",direct_branch,legacy_guard)
        legacy_include=parent.index("include(generated/rexglue.cmake)",legacy_guard)
        self.assertLess(direct_branch,direct_return)
        self.assertLess(direct_return,legacy_guard)
        self.assertLess(legacy_guard,legacy_include)
        self.assertIn("if(NOT HULK_ENABLE_TRANSITIONAL_REX_RUNTIME)",parent[legacy_guard:legacy_include])
        self.assertNotIn("set(HULK_ENABLE_TRANSITIONAL_REX_RUNTIME ON",direct)


    def test_candidate_workflow_runs_this_contract_before_private_download(self):
        workflow=WORKFLOW.read_text(encoding="utf-8")
        candidate=workflow.split("  native_recomp_candidate:",1)[1]
        self.assertIn("ci/test_hulk_nativepc_direct_xexrecomp_cmake.py",candidate)
        test_call=candidate.index("ci/test_hulk_nativepc_direct_xexrecomp_cmake.py")
        smoke_call=candidate.index("ci/test_hulk_native_process_capture.ps1")
        download=candidate.index("Download and authenticate original USA XEX")
        self.assertLess(test_call,smoke_call)
        self.assertLess(smoke_call,download)


    def test_candidate_workflow_authenticates_and_crosswalks_project_gamma_decompilation(self):
        workflow=WORKFLOW.read_text(encoding="utf-8")
        candidate=workflow.split("  native_recomp_candidate:",1)[1]
        self.assertIn("workflow_dispatch:",workflow)
        self.assertIn("hulk2008-x360-decomp-2026-12-28.zip",candidate)
        self.assertIn("https://github.com/GenryTheFox0/Project-Gamma/releases/download/v1.0.0/",candidate)
        self.assertIn("96379f47ee2c9f8926ac22f3b29e9e13d7c5436d4a4362139c3408890558aec6",candidate)
        self.assertIn("ci/test_import_gamma_decomp_archive.py",candidate)
        self.assertIn("ci/test_crosswalk_gamma_decomp.py",candidate)
        self.assertIn("ci/test_verify_gamma_stub_targets.py",candidate)
        self.assertIn("ci/import_gamma_decomp_archive.py $archive",candidate)
        self.assertIn("ci/crosswalk_gamma_decomp.py $archive --root $env:GITHUB_WORKSPACE",candidate)
        gamma=candidate.index("Verify Project GAMMA decompilation metadata and NativePC address crosswalk")
        xex=candidate.index("Download and authenticate original USA XEX")
        eor=candidate.index("Authenticate private EoR banks and PC UI bank")
        self.assertLess(xex,gamma)
        self.assertLess(gamma,eor)
        gamma_step=candidate[gamma:eor]
        self.assertNotIn("addresses.bin",gamma_step)
        self.assertIn("Get-FileHash -LiteralPath $archive -Algorithm SHA256",gamma_step)
        self.assertIn("ci/test_restore_usa_mapped_image.py",gamma_step)
        self.assertIn("ci/restore_usa_mapped_image.py $xex $mapped",gamma_step)
        self.assertIn("ci/verify_gamma_stub_targets.py $archive --mapped-image $mapped",gamma_step)
        self.assertIn("cryptography>=44,<48",gamma_step)
        self.assertIn("Remove-Item -LiteralPath $mapped -Force",gamma_step)



    def test_usa_class_catalog_is_generated_and_integrated(self):
        builder=BUILDER.read_text(encoding="utf-8")
        cmake=(ROOT/"native_port"/"CMakeLists.txt").read_text(encoding="utf-8")
        header=(ROOT/"native_port"/"src"/"eor_native_pc_original_arc_game_runtime.h").read_text(encoding="utf-8")
        impl=(ROOT/"native_port"/"src"/"eor_native_pc_original_arc_game_runtime.cpp").read_text(encoding="utf-8")
        generator=(ROOT/"ci"/"generate_usa_native_class_catalog.py").read_text(encoding="utf-8")
        self.assertIn("ci/generate_usa_native_class_catalog.py",builder)
        self.assertIn("eor_native_original_class_catalog_data.inc",builder)
        self.assertIn("PointerToRawData",generator)
        self.assertIn("TARGET=0x826CEFC0",generator)
        self.assertIn("COUNT=715",generator)
        self.assertIn("src/eor_original_class_catalog.cpp",cmake)
        self.assertIn("eor_native_original_class_catalog_test",cmake)
        self.assertIn("OriginalClasses() const",header)
        self.assertIn("NativeOriginalArcGameRuntime::OriginalClasses() const",impl)

    def test_direct_xexrecomp_path_bypasses_legacy_rexglue_target(self):
        direct=(ROOT/"native_port"/"recompiler"/"CMakeLists.txt").read_text(encoding="utf-8")
        parent=(ROOT/"native_port"/"CMakeLists.txt").read_text(encoding="utf-8")
        builder=BUILDER.read_text(encoding="utf-8")

        # The active Windows builder configures the separate TGP482 project,
        # pins its exact revision, and selects the direct XEXRecomp runtime.
        self.assertIn("Join-Path $RepoRoot 'native_port/recompiler'",builder)
        self.assertIn("'-S',$XexProject",builder)
        self.assertIn("set(HULK_XEX_SDK_REV f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e)",direct)
        self.assertIn("GIT_REPOSITORY https://github.com/TGP482/Xbox360XEXRecomp.git",direct)
        self.assertIn("GIT_TAG ${HULK_XEX_SDK_REV}",direct)
        self.assertIn("set(HULK_NATIVE_EOR_VULKAN_ONLY ON CACHE BOOL",direct)
        self.assertIn('add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/.."',direct)

        # The parent project's direct Vulkan-only branch returns before the
        # guarded legacy ReXGlue executable section is even evaluated.
        direct_branch=parent.index("if(HULK_NATIVE_EOR_VULKAN_ONLY)")
        legacy_guard=parent.index("option(HULK_ENABLE_TRANSITIONAL_REX_RUNTIME",direct_branch)
        direct_return=parent.index("return()",direct_branch,legacy_guard)
        legacy_include=parent.index("include(generated/rexglue.cmake)",legacy_guard)
        self.assertLess(direct_branch,direct_return)
        self.assertLess(direct_return,legacy_guard)
        self.assertLess(legacy_guard,legacy_include)
        self.assertIn("if(NOT HULK_ENABLE_TRANSITIONAL_REX_RUNTIME)",parent[legacy_guard:legacy_include])
        self.assertNotIn("set(HULK_ENABLE_TRANSITIONAL_REX_RUNTIME ON",direct)


if __name__=="__main__":
    unittest.main(verbosity=2)
