#!/usr/bin/env python3
"""No Hulk game data needed for diagnostic redaction regression tests."""
import unittest
from report_hulk_compiler_failure import (
    summarize, stage_report, hint_report, failed_source_tests, public_error_locations,
    cpu_baseline_rejections, safe_runtime_failures, failed_compile_context,
    diligent_replay_report, safe_public_compiler_context, private_diagnostic_class_report,
    duplicate_linker_detail_report, unresolved_linker_detail_report, ctest_failure_report, havok_image_failure_report,
)

class RedactionTests(unittest.TestCase):
    def test_compiler_codes_without_private_source(self):
        raw = (
            r'D:\a\path\native_x_renderer_git\src\renderer.cpp(120): '
            r'error C2664: sub_821ABCDE cannot convert default.xex' + '\n'
            r'D:\a\path\generated\hulk_recomp.13.cpp(29): error C2143: syntax' + '\n'
            r'D:\a\path\native_x_renderer_git\src\renderer.cpp(122): error C2664: other' + '\n'
        )
        out = '\n'.join(summarize(raw))
        self.assertIn('C2664 [renderer.cpp] count=2', out)
        self.assertIn('C2143 [source-unavailable]', out)
        self.assertNotIn('821ABCDE', out)
        self.assertNotIn('default.xex', out)
        self.assertNotIn('hulk_recomp.13.cpp', out)

    def test_no_raw_error_lines_or_credentials(self):
        raw = 'ModuleNotFoundError: No module named secret_thing\n'
        out = '\n'.join(summarize(raw))
        self.assertNotIn('secret_thing', out)
        self.assertIn('modulenotfounderror', out.lower())
        self.assertIn('No classified', '\n'.join(summarize('Build complete')))

    def test_stage_and_error_hints_only_whitelisted(self):
        raw = (
            'RUN: python D:\\\\code\\\\ci\\\\patch_sdk_hulk_index_cache.py D:\\\\secrets\\\\default.xex\n'
            'RUN: cmake --build out/build/win-amd64 --config Release --parallel\n'
            'RUN: rexglue.exe codegen D:\\\\private\\\\game\\\\default.xex\n'
            'error: unrecognized arguments: --secret=PASSWORD\n'
        )
        stages = ' '.join(stage_report(raw))
        hints = ' '.join(hint_report(raw))
        self.assertIn('python script=patch_sdk_hulk_index_cache.py', stages)
        self.assertIn('cmake', stages)
        self.assertIn('rexglue.exe', stages)
        self.assertNotIn('default.xex', stages)
        self.assertNotIn('PASSWORD', stages + hints)
        self.assertIn('invalid-cli-arguments', hints)

    def test_xenia_edge_failure_reports_exact_safe_stage_mode(self):
        raw = (
            "RUN: python D:\\work\\ci\\patch_sdk_hulk_xenia_edge.py "
            "index-pool D:\\private\\sdk\\default.xex\n"
            "RUN: python D:\\work\\ci\\patch_sdk_hulk_xenia_edge.py "
            "packed-mip D:\\private\\sdk\\default.xex\n"
            "ValueError: private source data sub_821ABCDE\n"
        )
        stages = " ".join(stage_report(raw))
        self.assertIn("script=patch_sdk_hulk_xenia_edge.py mode=index-pool", stages)
        self.assertIn("script=patch_sdk_hulk_xenia_edge.py mode=packed-mip", stages)
        self.assertNotIn("default.xex", stages)
        self.assertNotIn("821ABCDE", stages)

    def test_safe_source_test_name_without_xex_or_guest_backtrace(self):
        raw = (
            "FAIL: test_shader_exec_stage_bounds "
            "(sdk.TestShaderBounds)\n"
            "AssertionError: private XEX sub_821ABCDE text\n"
            "ERROR: test_native_index_hash "
            "(resources.TestOriginalEor)\n"
            "Traceback: default.xex with private PPC instructions\n"
        )
        out = " ".join(failed_source_tests(raw))
        self.assertIn("test_shader_exec_stage_bounds:1", out)
        self.assertIn("test_native_index_hash:1", out)
        self.assertNotIn("sub_821ABCDE", out)
        self.assertNotIn("default.xex", out)
        self.assertNotIn("AssertionError", out)
        self.assertIn("none-identified", " ".join(
            failed_source_tests("FAIL: private_name (sensitive)")))

    def test_safe_public_error_locations(self):
        raw = (
            r"D:\private\native_port\src\eor_xdk_hook_bridge.h:268:19: error: expected ')'" + "\n"
            r"D:\private\ci\sample.cpp(42,8): error C2220: secret data" + "\n"
            r"D:\private\generated\hulk_recomp.13.cpp:19:2: error: secret data" + "\n"
        )
        out = "\n".join(public_error_locations(raw))
        self.assertIn("eor_xdk_hook_bridge.h:268", out)
        self.assertIn("sample.cpp:42", out)
        self.assertNotIn("private", out)
        self.assertNotIn("secret", out)
        self.assertNotIn("hulk_recomp", out)

    def test_nested_native_source_error_locations(self):
        raw = (
            r"D:\private\native_port\src\launcher\native_input_win.cpp:321:9: fatal error: missing header" + "\n"
            r"D:\private\native_port\src\launcher\native_input_win.cpp(322,4): error C1083: private text" + "\n"
            r"D:\private\generated\launcher\private_recomp.cpp:19:2: error: secret" + "\n"
        )
        out = "\n".join(public_error_locations(raw))
        self.assertIn("native_input_win.cpp:321", out)
        self.assertIn("native_input_win.cpp:322", out)
        self.assertNotIn("private", out)
        self.assertNotIn("missing header", out)
        self.assertNotIn("private_recomp.cpp", out)

    def test_safe_traceback_frame_for_assertion_errors(self):
        raw = (
            "Traceback (most recent call last):\n"
            r'  File "D:\a\repo\ci\run_hulk_source_preflight.py", line 79, in main' + "\n"
            r'  File "D:\a\repo\ci\test_gen_native_x_hooks_probe.py", line 117, in <module>' + "\n"
            "    assert private_xex_blob\n"
            "AssertionError: private source bytes\n"
        )
        out = "\n".join(public_error_locations(raw))
        self.assertIn("test_gen_native_x_hooks_probe.py:117", out)
        self.assertNotIn("run_hulk_source_preflight.py:79", out)
        self.assertNotIn(r"D:\a", out)
        self.assertNotIn("private_xex_blob", out)
        self.assertNotIn("private source bytes", out)

    def test_public_compiler_errors_are_classified_without_echoing_private_paths(self):
        raw = (
            r"D:/a/repo/native_port/src/eor_effect_catalog.h:30:9: error: cannot use 'throw' with exceptions disabled" + "\n"
            r"D:/a/repo/native_port/src/eor_runtime_pixel_image.h(394,5): error C4530: C++ exception handler used, but unwind semantics are not enabled" + "\n"
            r"D:/a/repo/generated/hulk_recomp.13.cpp:12: error: private source" + "\n"
        )
        out = "\n".join(safe_public_compiler_context(raw))
        self.assertIn("eor_effect_catalog.h:30:exceptions_not_enabled", out)
        self.assertIn("eor_runtime_pixel_image.h:394:exceptions_not_enabled", out)
        self.assertNotIn("D:/a", out)
        self.assertNotIn("exceptions disabled", out)
        self.assertNotIn("hulk_recomp", out)

    def test_recompiler_source_errors_are_classified_without_generated_guest_paths(self):
        raw = (
            r"D:/a/repo/native_port/recompiler/src/common/hulk_native_eor_host.cpp:88:9: error: no member named private_value" + "\n"
            r"D:/a/repo/native_port/recompiler/src/common/hulk_native_eor_host.cpp:99:3: error: unresolved external symbol private_symbol" + "\n"
            r"D:/a/repo/native_port/recompiler/generated/game/ppc_recomp.13.cpp:101:9: error: private guest code" + "\n"
        )
        locations = "\n".join(public_error_locations(raw))
        context = "\n".join(safe_public_compiler_context(raw))
        self.assertIn("hulk_native_eor_host.cpp:88", locations)
        self.assertIn("hulk_native_eor_host.cpp:99", locations)
        self.assertIn("hulk_native_eor_host.cpp:88:compiler_type_or_member_lookup", context)
        self.assertIn("hulk_native_eor_host.cpp:99:linker_unresolved_symbol", context)
        self.assertNotIn("ppc_recomp", locations + context)
        self.assertNotIn("private_value", context)
        self.assertNotIn("private_symbol", context)

    def test_cpu_rejection_report_is_relative_and_hides_private_paths(self):
        raw = (
            "[HULK/CPU-REJECT] native_port/src/eor_native_frame.cpp /arch:AVX2\n"
            "[HULK/CPU-REJECT] generated-guest-source -march=native\n"
            "[HULK/CPU-REJECT] ../private/default.xex -mavx512f\n"
        )
        out = "\n".join(cpu_baseline_rejections(raw))
        self.assertEqual(out.count("cpu_baseline_reject="), 3)
        self.assertIn("native_port/src/eor_native_frame.cpp /arch:AVX2", out)
        self.assertIn("generated-guest-source -march=native", out)
        self.assertIn("source-path-unavailable -mavx512f", out)
        self.assertNotIn("default.xex", out)

    def test_cmake_fatal_error_reports_only_public_cmakelists_line(self):
        raw = (
            r"CMake Error at D:\a\repo\native_port\recompiler\CMakeLists.txt:462 (message):" + "\n"
            "Private source path and error body must remain hidden" + "\n"
        )
        out = "\n".join(public_error_locations(raw))
        self.assertIn("CMakeLists.txt:462", out)
        self.assertNotIn(r"D:\a", out)
        self.assertNotIn("Private source path", out)

    def test_relative_cmake_fatal_error_reports_only_cmakelists_line(self):
        raw = "CMake Error at CMakeLists.txt:463 (message):\nPrivate source path and error body must remain hidden\n"
        out = "\n".join(public_error_locations(raw))
        self.assertIn("CMakeLists.txt:463", out)
        self.assertNotIn("Private source path", out)

    def test_cmake_dependency_error_reports_basename_only(self):
        raw = (
            r"CMake Error at D:\a\_work\repo\native_port\recompiler\sdk\cmake\XexRecomp.cmake:91 (message):"
            + "\nPrivate dependency path and error body must remain hidden\n"
        )
        out = "\n".join(public_error_locations(raw))
        self.assertIn("XexRecomp.cmake:91", out)
        self.assertNotIn(r"D:\a", out)
        self.assertNotIn("_work", out)
        self.assertNotIn("Private dependency", out)

    def test_havok_image_failure_report_only_exposes_safe_case_and_line(self):
        raw = (
            "[HULK/HAVOK-IMAGE-ASSERT] case=owned-xbox line=91\n"
            "[HULK/HAVOK-IMAGE-EXCEPTION] case=unknown-signature\n"
            "[HULK/HAVOK-IMAGE-ASSERT] case=sub_824C1234 line=42\n"
        )
        out = " ".join(havok_image_failure_report(raw))
        self.assertIn("havok_image_failure=owned-xbox:assert-line-91", out)
        self.assertIn("havok_image_failure=unknown-signature:exception", out)
        self.assertNotIn("sub_824C1234", out)

    def test_ctest_failure_report_only_exposes_allowlisted_test_names(self):
        raw = (
            "[HULK/CTEST-FAIL] failed-test=eor_native_havok_backend_test\n"
            "[HULK/CTEST-FAIL] failed-test=eor_native_havok_scheduler_test\n"
            "[HULK/CTEST-FAIL] failed-test=eor_native_havok_fixed_provider_test\n"
            "[HULK/XEX-CTEST-FAIL] failed-test=hulk_xex_import_thunk_test\n"
            "[HULK/CTEST-FAIL] failed-test=sub_824C1234\n"
            "[HULK/XEX-CTEST-FAIL] failed-test=default_xex_bytes\n"
        )
        out = " ".join(ctest_failure_report(raw))
        self.assertIn("ctest_failed_test=eor_native_havok_backend_test", out)
        self.assertIn("ctest_failed_test=eor_native_havok_scheduler_test", out)
        self.assertIn("ctest_failed_test=eor_native_havok_fixed_provider_test", out)
        self.assertIn("ctest_failed_test=hulk_xex_import_thunk_test", out)
        self.assertNotIn("sub_824C1234", out)
        self.assertNotIn("default_xex_bytes", out)

    def test_ctest_failure_without_private_marker_is_identified_as_unavailable(self):
        raw = "Command failed with exit code 8: ctest.exe\n"
        out = " ".join(ctest_failure_report(raw))
        self.assertIn("ctest_failed_test=identity-not-emitted", out)


    def test_nativepc_cmake_stage_failure_is_reported_safely(self):
        raw = (
            r"RUN: cmake --build D:\\private\\out --target hulk_cloud_vulkan_pixel_test --parallel 4" + "\n"
            "Exception: Command failed with exit code 1: cmake" + "\n"
            "ninja: build stopped: subcommand failed" + "\n"
            "Expected one linked production Vulkan pixel test, found 0" + "\n"
        )
        stages = " ".join(stage_report(raw))
        hints = " ".join(hint_report(raw))
        details = " ".join(safe_runtime_failures(raw))
        self.assertIn("cmake target=hulk_cloud_vulkan_pixel_test", stages)
        self.assertIn("build-command-exit-nonzero", hints)
        self.assertIn("ninja-subcommand-failed", hints)
        self.assertIn("build_command_failure=cmake exit=1", details)
        self.assertIn("vulkan_pixel_test_executable_count=0", details)
        self.assertNotIn("private", stages + hints + details)

    def test_failed_diligent_compile_context_is_sanitized(self):
        raw = (
            r'FAILED: D:\private\build\Diligent-GraphicsAccessories.dir\src\ColorConversion.cpp.obj' + "\n"
            r'C:\Program Files\LLVM\bin\clang-cl.exe /nologo /TP /std:c++17 /MD /O2 /I"C:\VCTools\include" -march=x86-64-v2 -mno-avx -mno-avx2 /c ColorConversion.cpp' + "\n"
            "clang-cl: error: invalid argument provided to compiler" + "\n"
        )
        details = " ".join(failed_compile_context(raw))
        self.assertIn("failed_object=ColorConversion.cpp", details)
        self.assertIn("compiler=clang-cl", details)
        self.assertIn("include_switches=1", details)
        self.assertIn("cxx_standard=17", details)
        self.assertIn("avx2_disabled", details)
        self.assertIn("compiler_option_rejected", details)
        self.assertNotIn("private", details)
        self.assertNotIn("Program Files", details)

    def test_failed_dependency_diagnostics_are_scanned_past_short_command_window(self):
        raw = (
            "FAILED: C:/private/build/Diligent-GraphicsAccessories.dir/src/DynamicAtlasManager.cpp.obj\n"
            "C:/LLVM/bin/clang-cl.exe /nologo /TP /MD /O2 /I C:/SDK /c DynamicAtlasManager.cpp\n"
            + "\n".join(["note: build wrapper output"] * 14)
            + "\nDynamicAtlasManager.cpp:380:18: error: no template named 'make_unique' in namespace 'std'"
        )
        details = " ".join(failed_compile_context(raw))
        self.assertIn("cxx_standard=compiler_default", details)
        self.assertIn("compiler_type_or_member_lookup", details)
        self.assertIn("failed_object_error=DynamicAtlasManager.cpp:line=380:no template named 'make_unique' in namespace 'std'", details)
        self.assertNotIn("private", details)
        self.assertNotIn("LLVM", details)

    def test_diligent_replay_reports_exit_code_without_private_output(self):
        raw = (
            "[HULK/DILIGENT-REPLAY] source=ColorConversion.cpp compiler=clang-cl launcher=bypassed mode=serial\n"
            "[HULK/DILIGENT-REPLAY] source=ColorConversion.cpp return_code=0xC0000005 output_bytes=0\n"
            "[HULK/DILIGENT-REPLAY] source=ColorConversion.cpp failure_without_compiler_text=true\n"
            "[HULK/DILIGENT-REPLAY] source=DynamicAtlasManager.cpp return_code=0x00000000 output_bytes=31\n"
        )
        details = " ".join(diligent_replay_report(raw))
        self.assertIn(
            "diligent_replay=ColorConversion.cpp return_code=0XC0000005 output_bytes=0",
            details,
        )
        self.assertIn("diligent_replay_no_compiler_text=ColorConversion.cpp", details)
        self.assertIn(
            "diligent_replay=DynamicAtlasManager.cpp return_code=0X00000000 output_bytes=31",
            details,
        )
        self.assertNotIn("clang-cl", details)
        self.assertNotIn("private", details)

    def test_diligent_replay_compiler_error_is_classified_not_echoed(self):
        raw = (
            "[HULK/DILIGENT-REPLAY] compiler_error=ColorConversion.cpp:line=78:"
            "no member named hidden_symbol in namespace std at C:\\\\private\\\\runner\\\\source.cpp\n"
        )
        details = " ".join(diligent_replay_report(raw))
        self.assertIn(
            "diligent_replay_error=ColorConversion.cpp:line=78:compiler_type_or_member_lookup",
            details,
        )
        self.assertNotIn("hidden_symbol", details)
        self.assertNotIn("private", details)
        self.assertNotIn("runner", details)

    def test_diligent_replay_ignores_untrusted_source_and_error_types(self):
        raw = (
            "[HULK/DILIGENT-REPLAY] source=private_recomp.cpp return_code=0xC0000005 output_bytes=0\n"
            "[HULK/DILIGENT-REPLAY] source=ColorConversion.cpp process_start_error=PrivatePathError\n"
            "[HULK/DILIGENT-REPLAY] compiler_error=private.cpp:line=9:secret\n"
        )
        details = " ".join(diligent_replay_report(raw))
        self.assertIn("diligent_replay=not-reached-or-no-allowlisted-output", details)
        self.assertNotIn("private", details)
        self.assertNotIn("secret", details)

    def test_private_generated_diagnostics_are_classified_without_paths_or_messages(self):
        raw = (
            r"D:\\a\\private\\generated\\ppc_recomp.12.cpp(44): error C2065: undeclared identifier private_symbol" + "\n"
            r"D:\\a\\private\\generated\\ppc_recomp.13.cpp(45): error C2664: no matching function private_symbol" + "\n"
            r"D:\\a\\private\\generated\\ppc_recomp.14.cpp(46): error LNK2019: unresolved external symbol private_symbol" + "\n"
        )
        out = " ".join(private_diagnostic_class_report(raw))
        self.assertIn("compiler_code_C2065 count=1", out)
        self.assertIn("compiler_code_C2664 count=1", out)
        self.assertIn("compiler_code_LNK2019 count=1", out)
        self.assertIn("compiler_undeclared_identifier count=1", out)
        self.assertIn("compiler_overload_or_conversion count=1", out)
        self.assertIn("linker_unresolved_symbol count=1", out)
        self.assertNotIn("ppc_recomp", out)
        self.assertNotIn("private_symbol", out)
        self.assertNotIn("D:\\\\a", out)


    def test_msvc_duplicate_symbols_report_source_object_ownership(self):
        raw = (
            r"D:\a\repo\out\CMakeFiles\incredible_hulk.dir\__\src\eor_guest_memory.cpp.obj : error LNK2005: "
            r'"bool __cdecl hulk::eor::ReadGuestMemory(void)" (?ReadGuestMemory@@YA_NXZ) '
            r"already defined in D:\a\repo\out\CMakeFiles\hulk_native_core.dir\src\eor_guest_memory.cpp.obj"
            + "\n"
        )
        out = "\n".join(duplicate_linker_detail_report(raw))
        self.assertIn("linker_duplicate_records=1", out)
        self.assertIn("LNK2005", out)
        self.assertIn("hulk::eor::ReadGuestMemory(void)", out)
        self.assertIn("incredible_hulk:src/eor_guest_memory.cpp.obj", out)
        self.assertIn("hulk_native_core:src/eor_guest_memory.cpp.obj", out)
        self.assertNotIn("D:\\a", out)
        self.assertNotIn("repo", out)

    def test_lld_duplicate_symbols_report_both_targets_and_redact_guest_symbols(self):
        raw = (
            r"lld-link: error: duplicate symbol: hulk::eor::RegisterCapture()" + "\n"
            r">>> defined at D:\a\repo\out\CMakeFiles\hulk_native_core.dir\src\eor_xex_runtime_mode.cpp.obj" + "\n"
            r">>> defined at D:\a\repo\out\CMakeFiles\hulk_eor_native_resources.dir\src\eor_xex_runtime_mode.cpp.obj" + "\n"
            r"lld-link: error: duplicate symbol: sub_824C1234" + "\n"
            r">>> defined at D:\a\repo\out\CMakeFiles\incredible_hulk.dir\generated\game\ppc_recomp.12.cpp.obj" + "\n"
            r">>> defined at D:\a\repo\out\CMakeFiles\incredible_hulk.dir\generated\game\ppc_recomp.13.cpp.obj"
        )
        out = "\n".join(duplicate_linker_detail_report(raw))
        self.assertIn("linker_duplicate_records=2", out)
        self.assertIn("hulk::eor::RegisterCapture()", out)
        self.assertIn("hulk_native_core:src/eor_xex_runtime_mode.cpp.obj", out)
        self.assertIn("hulk_eor_native_resources:src/eor_xex_runtime_mode.cpp.obj", out)
        self.assertIn("<private/generated-symbol>", out)
        self.assertNotIn("824C1234", out)
        self.assertNotIn("ppc_recomp", out)
        self.assertNotIn("D:\\a", out)

    def test_generic_linker_object_basename_keeps_xex_named_public_cpp(self):
        raw = (
            r"lld-link: error: duplicate symbol: hulk::eor::GuestCapture()" + "\n"
            r">>> defined at D:\runner\temp\eor_xex_host_bridge.cpp.obj" + "\n"
            r">>> defined at D:\runner\temp\eor_xdk_guest_memory.cpp.obj"
        )
        out = "\n".join(duplicate_linker_detail_report(raw))
        self.assertIn("hulk::eor::GuestCapture()", out)
        self.assertIn("object:eor_xex_host_bridge.cpp.obj", out)
        self.assertIn("object:eor_xdk_guest_memory.cpp.obj", out)
        self.assertNotIn("D:\\runner", out)
        self.assertNotIn("GuestCapture", out.split("symbol=",1)[1].split(" objects=",1)[0] if "<private/generated-symbol>" in out else "")
    def test_duplicate_report_ignores_nonduplicate_errors_and_hides_absolute_objects(self):
        raw = (
            r"foo.cpp.obj : error LNK2019: unresolved external symbol private_symbol" + "\n"
            r"note: C:\private\repo\foo.cpp.obj" + "\n"
            r"error: no matching function for call to std::invoke"
        )
        out = " ".join(duplicate_linker_detail_report(raw))
        self.assertEqual(out, "linker_duplicate_details=none-identified")
        self.assertNotIn("private", out)
    def test_msvc_unresolved_symbols_report_safe_symbol_and_object_owner(self):
        raw = (
            r"D:\a\repo\out\CMakeFiles\incredible_hulk.dir\src\main.cpp.obj : error LNK2019: unresolved external symbol "
            r'"bool __cdecl hulk::eor::StartGpu(void)" (?StartGpu@@YA_NXZ) referenced in function "main"'
            + "\n"
        )
        out = "\n".join(unresolved_linker_detail_report(raw))
        self.assertIn("linker_unresolved_records=1", out)
        self.assertIn("LNK2019", out)
        self.assertIn("hulk::eor::StartGpu(void)", out)
        self.assertIn("incredible_hulk:src/main.cpp.obj", out)
        self.assertNotIn("D:\\a", out)
        self.assertNotIn("StartGpu@@", out)

    def test_lld_unresolved_generated_guest_symbol_and_object_are_redacted(self):
        raw = (
            "lld-link: error: undefined symbol: __imp__sub_824C1234\n"
            r">>> referenced by D:\a\repo\out\CMakeFiles\incredible_hulk.dir\generated\game\ppc_recomp.13.cpp.obj"
        )
        out = "\n".join(unresolved_linker_detail_report(raw))
        self.assertIn("linker_unresolved_records=1", out)
        self.assertIn("undefined-symbol", out)
        self.assertIn("<private/generated-symbol>", out)
        self.assertIn("incredible_hulk:<generated-object>", out)
        self.assertNotIn("824C1234", out)
        self.assertNotIn("ppc_recomp", out)
        self.assertNotIn("D:\\a", out)

    def test_unresolved_report_ignores_non_linker_errors(self):
        raw = "error C2065: unresolved external symbol text used in a syntax test\n"
        out = " ".join(unresolved_linker_detail_report(raw))
        self.assertEqual(out, "linker_unresolved_details=none-identified")


    def test_error_group_count_limit(self):

        raw = '\n'.join(f'file{i}.cpp: error C{i+1000}: private token' for i in range(50))
        out = summarize(raw, cap=3)
        self.assertEqual(len(out), 4)
        self.assertIn('classified_error_lines=50', out[-1])

if __name__ == '__main__':
    unittest.main()
