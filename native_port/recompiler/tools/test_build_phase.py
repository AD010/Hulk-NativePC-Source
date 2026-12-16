#!/usr/bin/env python3
"""Regression tests for safe public diagnostics from private build logs."""
import unittest
from pathlib import Path
from build_phase import diagnostics


class BuildPhaseDiagnosticsTests(unittest.TestCase):
    def test_reports_public_cpp_fixture_errors(self):
        log = r"D:\a\Hulk\Hulk\native_port/recompiler\tests\fixture.cpp:17:9: error: no matching function for call to 'Draw'"
        records = list(diagnostics(log))
        self.assertEqual(len(records), 1)
        self.assertIn("native_port/recompiler/tests/fixture.cpp:17:9: error:", records[0])
        self.assertIn("no matching function", records[0])

    def test_reports_cmake_errors_without_runner_paths_or_urls(self):
        log = (
            "CMake Error at C:\\hostedtoolcache\\cmake\\FetchContent.cmake:123 (message):\n"
            "  Could not download https://example.invalid/private.zip token=supersecret\n"
            "Call Stack (most recent call first):\n"
            "  CMakeLists.txt:44 (FetchContent_MakeAvailable)\n"
        )
        records = list(diagnostics(log))
        rendered = "\n".join(records)
        self.assertIn("CMake Error at FetchContent.cmake:123 (message)", rendered)
        self.assertIn("Could not download", rendered)
        self.assertNotIn("supersecret", rendered)
        self.assertNotIn("https://", rendered)
        self.assertNotIn("C:\\hostedtoolcache", rendered)


    def test_reports_windows_crt_deprecation_without_paths(self):
        log = r"D:\a\_temp\hulk-native-stage\methods.inc:12:8: error: 'fopen' is deprecated: This function may be unsafe"
        records = list(diagnostics(log))
        self.assertEqual(len(records), 1)
        self.assertIn("'fopen' is deprecated", records[0])
        self.assertNotIn("D:\\a\\_temp", records[0])


    def test_reports_unusual_public_cpp_diagnostics(self):
        log = r"D:\a\Hulk\Hulk\native_port\src\eor_runtime.cpp:31:4: error: call to deleted function 'Submit'"
        records = list(diagnostics(log))
        self.assertEqual(len(records), 1)
        self.assertIn("eor_runtime.cpp:31:4: error: call to deleted function", records[0])

    def test_classifies_private_generated_game_code_without_source_text(self):
        log = r"D:\a\Hulk\Hulk\generated\game\ppc_recomp.27.cpp:1902:5: error: use of undeclared identifier 'private_symbol'"
        records = list(diagnostics(log))
        self.assertEqual(len(records), 1)
        self.assertIn("Generated/private game-code compile failure: ppc_recomp.27.cpp:1902:5", records[0])
        self.assertNotIn("private_symbol", records[0])
        self.assertNotIn("generated\\game", records[0])

    def test_reports_sanitized_ninja_failure_context(self):
        log = "\n".join([
            "FAILED: generated/game/ppc_recomp.0.obj",
            "clang-cl.exe @D:\\a\\_temp\\private.rsp",
            "generated/game/ppc_recomp.0.cpp(71,3): error: undefined symbol sub_826432F0",
            "ninja: build stopped: subcommand failed.",
        ])
        records = list(diagnostics(log))
        self.assertTrue(any("FAILED target: ppc_recomp.0.obj" in x for x in records))
        self.assertTrue(any("Generated/private game-code compile failure:" in x for x in records))
        joined = "\n".join(records)
        self.assertNotIn("D:\\\\a\\\\_temp", joined)
        self.assertNotIn("sub_826432F0", joined)

    def test_msvc_warnings_do_not_hide_later_host_errors(self):
        warnings = [
            rf"D:\\a\\Hulk\\Hulk\\diligent-core\\src\\vk\\warning{i}.cpp({i+1},4): warning C4996: deprecated"
            for i in range(35)
        ]
        error = r"D:\\a\\Hulk\\Hulk\\native_port/recompiler\\src\\common\\hulk_native_eor_host.cpp(39,5): error C2065: undeclared identifier"
        records = list(diagnostics("\n".join(warnings + [error])))
        self.assertTrue(any("hulk_native_eor_host.cpp:39:5: error:" in x for x in records))
        self.assertFalse(any("warning:" in x for x in records))

    def test_ctest_failure_is_reported_without_private_paths(self):
        log = "\n".join([
            "Start 8: hulk_xex_cvar_compat_test",
            "8/10 Test #8: hulk_xex_cvar_compat_test ..........***Exception: SegFault 0.01 sec",
            "FAIL: CVar float conversion mismatch at line 27",
            "D:\\a\\_temp\\private\\runner.log",
            "The following tests FAILED:",
            "  8 - hulk_xex_cvar_compat_test (SEGFAULT)",
            "80% tests passed, 2 tests failed out of 10",
        ])
        records = list(diagnostics(log))
        self.assertIn("CTest failed: hulk_xex_cvar_compat_test (Exception)", records)
        self.assertIn("Test assertion: CVar float conversion mismatch at line 27", records)
        self.assertIn("CTest failed: hulk_xex_cvar_compat_test (SEGFAULT)", records)
        self.assertIn("CTest summary: 80% passed; 2 failed of 10", records)
        self.assertNotIn("D:\\a\\_temp", "\n".join(records))

    def test_source_context_words_do_not_consume_failure_diagnostic_budget(self):
        log = "\n".join([
            "789 | auto Type = TokenType::Undefined;",
            '352 | LOG_ERROR_MESSAGE("FindFirstFile failed with error code ", GetLastError());',
            "886 | const auto& LastTokenType = !Tokens.empty() ? Tokens.back().GetType() : TokenType::Undefined;",
            "FAILED: generated/game/ppc_recomp.19.obj",
            "clang-cl.exe @D:\\a\\_temp\\private.rsp",
            "generated/game/ppc_recomp.19.cpp(184,7): error C2065: 'private_xex_symbol' undeclared identifier",
            "ninja: build stopped: subcommand failed.",
        ])
        records = list(diagnostics(log))
        self.assertEqual(len(records), 3)
        self.assertIn("FAILED target: ppc_recomp.19.obj", records)
        self.assertIn("Generated/private game-code compile failure: ppc_recomp.19.cpp:184:7 (source details withheld)", records)
        self.assertIn("Build tool: build stopped: subcommand failed.", records)
        rendered = "\n".join(records)
        self.assertNotIn("TokenType::Undefined", rendered)
        self.assertNotIn("error code", rendered)
        self.assertNotIn("private_xex_symbol", rendered)
        self.assertNotIn("D:\\a\\_temp", rendered)

    def test_reports_compiler_driver_errors(self):
        log = "clang++: error: unsupported option '-funknown-flag'"
        self.assertEqual(list(diagnostics(log)), ["clang++: error: unsupported option '-funknown-flag'"])

    def test_reports_msvc_linker_errors_and_redacts_generated_symbols(self):
        log = (
            "LINK : fatal error LNK2001: unresolved external symbol "
            "__imp__sub_826432F0"
        )
        self.assertEqual(
            list(diagnostics(log)),
            ["LINK: fatal error LNK2001: unresolved external symbol <generated PPC symbol withheld>"],
        )

    def test_reports_msvc_missing_library_without_runner_paths(self):
        log = r"LINK : fatal error LNK1104: cannot open file 'D:\a\_temp\private.lib'"
        records = list(diagnostics(log))
        self.assertEqual(len(records), 1)
        self.assertIn("LINK: fatal error LNK1104:", records[0])
        self.assertNotIn("D:\\a\\_temp", records[0])


    def test_reports_clang_cl_windows_style_host_errors(self):
        log = r"D:\a\Hulk\Hulk\native_port/recompiler\src\game\tu1_hooks.cpp(1771,28): error: no member named 'Remember' in 'OriginalObservedPassHistory'"
        records = list(diagnostics(log))
        self.assertEqual(len(records), 1)
        self.assertIn("tu1_hooks.cpp:1771:28: error:", records[0])
        self.assertIn("no member named", records[0])
        self.assertNotIn("D:\\a\\Hulk", records[0])

    def test_hides_generated_windows_style_host_error_symbols(self):
        log = r"D:\a\Hulk\Hulk\generated\game\ppc_recomp.9.cpp(401,7): error C2065: 'private_xex_symbol' undeclared identifier"
        records = list(diagnostics(log))
        self.assertEqual(len(records), 1)
        self.assertIn("Generated/private game-code compile failure: ppc_recomp.9.cpp:401:7", records[0])
        self.assertNotIn("private_xex_symbol", records[0])


    def test_reports_safe_python_exception_summary(self):
        log = (
            "Traceback (most recent call last):\n"
            "  File \"D:\\a\\_temp\\patch.py\", line 9, in <module>\n"
            "ValueError: Unexpected Vulkan source anchor\n"
        )
        records = list(diagnostics(log))
        self.assertTrue(any("ValueError: Unexpected Vulkan source anchor" in x for x in records))
        self.assertFalse(any("D:\\a\\" in x for x in records))


    def test_reports_temporary_shader_fixture_compiler_errors(self):
        log = r"D:\a\_temp\hulk-sdk-shader-123\metadata.cpp:41:7: error: no member named 'shader' in 'ShaderEntry'"
        records = list(diagnostics(log))
        self.assertEqual(len(records), 1)
        self.assertIn("metadata.cpp:41:7: error:", records[0])
        self.assertIn("no member named", records[0])
        self.assertNotIn("D:\\a\\_temp", records[0])

    def test_reports_shader_test_python_failure_frame(self):
        log = (
            '  File "D:\\a\\Hulk\\Hulk\\native_port/recompiler\\tools\\test_shader_sdk.py", line 221, in main\n'
            "subprocess.CalledProcessError: Command failed\n"
        )
        rendered = "\n".join(diagnostics(log))
        self.assertIn("test_shader_sdk.py:221 (main)", rendered)
        self.assertIn("subprocess command failed", rendered)


    def test_preserves_diagnostic_execution_order(self):
        log = (
            "[HULK_SHADER_QA] constructors vertex_mode=0 pixel_mode=0\n"
            "[HULK_SHADER_QA] constructors vertex_mode=0 pixel_mode=2\n"
        )
        self.assertEqual(
            list(diagnostics(log)),
            [
                "[HULK_SHADER_QA] constructors vertex_mode=0 pixel_mode=0",
                "[HULK_SHADER_QA] constructors vertex_mode=0 pixel_mode=2",
            ],
        )

    def test_reports_only_whitelisted_cvar_startup_markers(self):
        log = "\n".join([
            "1: [CVAR] global-before",
            "1: [CVAR] global-bool",
            "1: [CVAR] entered main",
            r"1: [CVAR] private-address 0x12345678",
        ])
        records = list(diagnostics(log))
        self.assertEqual(records, [
            "[CVAR] global-before",
            "[CVAR] global-bool",
            "[CVAR] entered main",
        ])

    def test_reports_safe_shader_progress_marker(self):
        records = list(diagnostics("[HULK_SHADER_QA] metadata fixture compile"))
        self.assertEqual(records, ["[HULK_SHADER_QA] metadata fixture compile"])

    def test_suppresses_asset_sources_but_classifies_generated_code(self):
        asset = r"D:\a\Hulk\Hulk\assets\runtime\private.cpp:1:1: error: no matching function call"
        generated = r"D:\a\Hulk\Hulk\generated\runtime\private.cpp:2:1: error: no matching function call"
        self.assertEqual(list(diagnostics(asset)), [])
        self.assertEqual(
            list(diagnostics(generated)),
            ["Generated/private game-code compile failure: private.cpp:2:1 (source details withheld)"],
        )


class DiligentClangClPolicyTests(unittest.TestCase):
    def test_clang_cl_disables_global_msvc_and_clang_isa_flags(self):
        root = Path(__file__).resolve().parents[3]
        cmake = (root / "native_port" / "CMakeLists.txt").read_text(encoding="utf-8")
        helper_start = cmake.index("function(hulk_prepare_diligent_clangcl_release_flags)")
        helper_end = cmake.index("endfunction()", helper_start)
        helper = cmake[helper_start:helper_end]
        self.assertIn('if(MSVC AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")', helper)
        self.assertIn('set(DILIGENT_MSVC_RELEASE_COMPILE_OPTIONS "" CACHE STRING', helper)
        self.assertIn('set(DILIGENT_CLANG_RELEASE_COMPILE_OPTIONS "" CACHE STRING', helper)
        helper_calls = [
            index for index in range(len(cmake))
            if cmake.startswith("hulk_prepare_diligent_clangcl_release_flags()", index)
        ]
        self.assertEqual(len(helper_calls), 2)
        subdirectory_calls = [
            index for index in range(len(cmake))
            if cmake.startswith('add_subdirectory("${_hulk_diligent_source}"', index)
        ]
        self.assertEqual(len(subdirectory_calls), 2)
        for helper_index, subdirectory_index in zip(helper_calls, subdirectory_calls):
            self.assertLess(helper_index, subdirectory_index)
        self.assertIn('if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")', cmake)
        self.assertIn("target_compile_options(Diligent-GraphicsEngineVk-static PRIVATE -mavx2)", cmake)
        self.assertIn("target_compile_options(Diligent-Common PRIVATE -mavx2)", cmake)
        self.assertIn("target_compile_options(Diligent-GraphicsEngineVk-static PRIVATE /arch:AVX2)", cmake)
        self.assertIn("target_compile_options(Diligent-Common PRIVATE /arch:AVX2)", cmake)


    def test_clang_cl_enables_exceptions_on_diligentcore_only(self):
        root = Path(__file__).resolve().parents[3]
        cmake = (root / "native_port/recompiler" / "CMakeLists.txt").read_text(encoding="utf-8")
        native_subdir = cmake.index(
            'add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/.."'
        )
        exception_policy = cmake.index(
            "target_compile_options(Diligent-BuildSettings INTERFACE /EHsc)",
            native_subdir,
        )
        bridge_target = cmake.index("add_library(hulk_xex_eor_bridge STATIC", native_subdir)
        self.assertLess(native_subdir, exception_policy)
        self.assertLess(exception_policy, bridge_target)
        self.assertIn("if(NOT TARGET Diligent-BuildSettings OR NOT TARGET Diligent-Common)", cmake)
        self.assertIn("target_compile_options(Diligent-Win32Platform PRIVATE /EHsc)", cmake)
        self.assertIn("target_compile_options(Diligent-BasicPlatform PRIVATE /EHsc)", cmake)

    def test_clang_cl_enables_exceptions_on_standalone_spirv_targets(self):
        root = Path(__file__).resolve().parents[3]
        cmake = (root / "native_port/recompiler" / "CMakeLists.txt").read_text(encoding="utf-8")
        native_subdir = cmake.index(
            'add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/.."'
        )
        bridge_target = cmake.index("add_library(hulk_xex_eor_bridge STATIC", native_subdir)
        exception_targets = (
            "SPIRV-Tools-static",
            "SPIRV-Tools-opt",
            "spirv-cross-core",
            "spirv-cross-glsl",
            "Diligent-ShaderTools",
        )
        for target in exception_targets:
            self.assertIn(target, cmake[native_subdir:bridge_target])
        self.assertIn(
            "target_compile_options(${_target} PRIVATE /EHsc)",
            cmake[native_subdir:bridge_target],
        )
        self.assertIn(
            'if(NOT TARGET spirv-cross-core)',
            cmake[native_subdir:bridge_target],
        )

    def test_clang_cl_host_exception_options_cover_xex_mode_guard(self):
        root = Path(__file__).resolve().parents[3]
        cmake = (root / "native_port/recompiler" / "CMakeLists.txt").read_text(encoding="utf-8")
        for target in ("xex_symbols", "xex_recomp", "HulkXexNative", "hulk_xex_eor_bridge"):
            self.assertIn(f"target_compile_options({target} PRIVATE /EHsc)", cmake)
        source_policy = cmake[cmake.index("set_source_files_properties(",
                                            cmake.index("add_library(hulk_xex_eor_bridge STATIC")):]
        for source in ("eor_xdk_hook_bridge.cpp", "eor_xex_host_bridge.cpp"):
            self.assertIn(source, source_policy)
        self.assertIn('PROPERTIES COMPILE_OPTIONS "/EHsc")', source_policy)
        self.assertNotIn("target_compile_options(${target}_code PRIVATE /EHsc)", cmake)

        # The generated PPC target may include the mode header with exceptions
        # disabled. Keep try/catch only in the separately compiled host TU.
        root = Path(__file__).resolve().parents[3]
        mode_header = (root / "native_port" / "src" / "eor_xex_runtime_mode.h").read_text(encoding="utf-8")
        mode_source = (root / "native_port" / "src" / "eor_xex_runtime_mode.cpp").read_text(encoding="utf-8")
        self.assertIn("SourceCaptureCallback", mode_header)
        self.assertNotIn("try {", mode_header)
        self.assertIn("catch(...)", mode_source)
        native_cmake = (root / "native_port" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("src/eor_xex_runtime_mode.cpp", native_cmake)


if __name__ == "__main__":
    unittest.main()
