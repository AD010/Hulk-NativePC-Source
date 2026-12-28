#!/usr/bin/env python3
"""Protect the direct XEXRecomp QA candidate's real delayed-code DLL and CPU floor."""
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[1]
CMAKE=ROOT/"native_port"/"recompiler"/"CMakeLists.txt"
BUILDER=ROOT/"ci"/"build_hulk_nativepc_direct.ps1"
PACKER=ROOT/"native_port"/"recompiler"/"tools"/"package_xexrecomp_qa.py"
WORKFLOW=ROOT/".github"/"workflows"/"hulk-free-windows.yml"


class DirectXexRecompBuildTests(unittest.TestCase):
    def test_generated_guest_dll_does_not_inherit_native_or_avx_isa(self):
        source=CMAKE.read_text(encoding="utf-8")
        start=source.index("add_xex_image(incredible_hulk default.xex")
        end=source.index("# Produce the exact USA function-import inventory",start)
        block=source[start:end]
        self.assertIn("TARGET incredible_hulk_code",block)
        self.assertIn("list(REMOVE_ITEM _hulk_guest_code_options -march=native -mavx -mavx2 /arch:AVX /arch:AVX2)",block)
        self.assertIn("-march=x86-64-v2 -mno-avx -mno-avx2",block)
        self.assertNotIn("target_compile_options(incredible_hulk_code PRIVATE -march=native",block)

    def test_builder_compiles_both_delay_load_exe_and_code_dll(self):
        builder=BUILDER.read_text(encoding="utf-8")
        exe=builder.index("'--target','incredible_hulk'")
        dll=builder.index("'--target','incredible_hulk_code'")
        self.assertLess(exe,dll)
        self.assertIn("The executable delay-loads the translated PPC function library.",builder)
        self.assertIn("eor_havok_native_finish_dispatch.cpp",builder)
        self.assertIn("eor_havok_native_job_pop_dispatch.cpp",builder)
        self.assertIn("eor_havok_motion_accumulator.cpp",builder)

    def test_package_requires_and_audits_the_exact_code_dll(self):
        package=PACKER.read_text(encoding="utf-8")
        self.assertIn('code_dll=build/"incredible_hulk.dll"',package)
        self.assertIn('audit_amd64_pe(code_dll.read_bytes())',package)
        self.assertIn('add("incredible_hulk.dll",code_dll)',package)
        self.assertIn('"incredible_hulk.dll"',package.split("required={",1)[1].split("}",1)[0])


    def test_cmake_capture_drains_child_stdout_and_stderr_outside_powershell_error_stream(self):
        builder=(ROOT/"ci"/"build_hulk_nativepc_direct.ps1").read_text(encoding="utf-8")
        for marker in (
            "[System.Diagnostics.ProcessStartInfo]::new()",
            "RedirectStandardOutput = $true",
            "RedirectStandardError = $true",
            "ConvertTo-WindowsProcessArgument -Value ([string]$argument)",
            "StandardOutput.ReadToEndAsync()",
            "StandardError.ReadToEndAsync()",
            "cmake-process-streams-captured",
            "Select-Object -First 1",
            "$cmakeExecutable = [string]$cmakeCommand.Path",
            "Test-Path -LiteralPath $cmakeExecutable -PathType Leaf",
            "cmake-executable-resolved",
        ):
            self.assertIn(marker,builder)
        self.assertNotIn("& cmake @cmakeArgs 2>&1",builder)
        self.assertNotIn("$cmakeCommand.Source",builder)

    def test_cmake_capture_splits_all_crlf_and_lf_output_lines(self):
        builder=BUILDER.read_text(encoding="utf-8")
        self.assertIn("[System.Text.RegularExpressions.Regex]::Split($cmakeStdout, '\r?\n')",builder)
        self.assertIn("[System.Text.RegularExpressions.Regex]::Split($cmakeStderr, '\r?\n')",builder)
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
        self.assertIn("function ConvertTo-WindowsProcessArgument",builder)
        self.assertIn("$startInfo.Arguments = $encodedArguments -join ' '",builder)
        self.assertIn("2 * $backslashCount + 1",builder)
        self.assertNotIn(".ArgumentList",builder)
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
        self.assertLess(candidate.index("Map DiligentCore to a short workspace drive"),candidate.index("Configure Visual Studio x64 environment"))

    def test_candidate_workflow_runs_this_contract_before_private_download(self):
        workflow=WORKFLOW.read_text(encoding="utf-8")
        candidate=workflow.split("  native_recomp_candidate:",1)[1]
        self.assertIn("ci/test_hulk_nativepc_direct_xexrecomp_cmake.py",candidate)
        test_call=candidate.index("ci/test_hulk_nativepc_direct_xexrecomp_cmake.py")
        download=candidate.index("Download and authenticate original USA XEX")
        self.assertLess(test_call,download)


if __name__=="__main__":
    unittest.main(verbosity=2)
