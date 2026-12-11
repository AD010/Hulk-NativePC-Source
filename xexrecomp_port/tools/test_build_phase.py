#!/usr/bin/env python3
"""Regression tests for safe public diagnostics from private build logs."""
import unittest
from build_phase import diagnostics


class BuildPhaseDiagnosticsTests(unittest.TestCase):
    def test_reports_public_cpp_fixture_errors(self):
        log = r"D:\a\Hulk\Hulk\xexrecomp_port\tests\fixture.cpp:17:9: error: no matching function for call to 'Draw'"
        records = list(diagnostics(log))
        self.assertEqual(len(records), 1)
        self.assertIn("xexrecomp_port/tests/fixture.cpp:17:9: error:", records[0])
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

    def test_reports_safe_python_exception_summary(self):
        log = (
            "Traceback (most recent call last):\n"
            "  File \"D:\\a\\_temp\\patch.py\", line 9, in <module>\n"
            "ValueError: Unexpected Vulkan source anchor\n"
        )
        records = list(diagnostics(log))
        self.assertTrue(any("ValueError: Unexpected Vulkan source anchor" in x for x in records))
        self.assertFalse(any("D:\\a\\" in x for x in records))

    def test_suppresses_generated_and_private_game_source(self):
        log = (
            r"D:\a\Hulk\Hulk\assets\runtime\private.cpp:1:1: error: no matching function call"
            "\n"
            r"D:\a\Hulk\Hulk\generated\runtime\private.cpp:2:1: error: no matching function call"
        )
        self.assertEqual(list(diagnostics(log)), [])


if __name__ == "__main__":
    unittest.main()
