import unittest

from replay_diligent_compile import (
    audit_diligent_launchers,
    compiler_argv,
    format_return_code,
    safe_compiler_errors,
    select_compile_entry,
)


class ReplayDiligentCompileTests(unittest.TestCase):
    def test_selects_only_the_named_graphics_accessories_source(self):
        database = [
            {"file": r"C:\work\DiligentCore\Graphics\GraphicsAccessories\src\ColorConversion.cpp",
             "directory": r"C:\work\build", "arguments": [r"C:\LLVM\bin\clang-cl.exe", "/c", "ColorConversion.cpp"]},
            {"file": r"C:\work\other\ColorConversion.cpp",
             "directory": r"C:\work\build", "arguments": [r"C:\LLVM\bin\clang-cl.exe", "/c", "ColorConversion.cpp"]},
        ]
        selected = select_compile_entry(database, "ColorConversion.cpp")
        self.assertIn("GraphicsAccessories", selected["file"])

    def test_removes_only_the_sccache_launcher(self):
        entry = {
            "arguments": [
                r"D:\cache\sccache.exe",
                r"C:\LLVM\bin\clang-cl.exe",
                "/nologo",
                "/c",
                "ColorConversion.cpp",
            ]
        }
        argv = compiler_argv(entry)
        self.assertEqual(argv[0], r"C:\LLVM\bin\clang-cl.exe")
        self.assertIn("/nologo", argv)

    def test_launcher_audit_rejects_sccache_for_diligent_objects(self):
        database = [
            {
                "file": rf"C:\\work\\DiligentCore\\Graphics\\GraphicsAccessories\\src\\{source}",
                "arguments": [
                    r"D:\\cache\\sccache.exe",
                    r"C:\\LLVM\\bin\\clang-cl.exe",
                    "/c",
                    source,
                ],
            }
            for source in ("ColorConversion.cpp", "DynamicAtlasManager.cpp")
        ]
        self.assertEqual(
            audit_diligent_launchers(database),
            [
                "source=ColorConversion.cpp launcher=sccache",
                "source=DynamicAtlasManager.cpp launcher=sccache",
            ],
        )

    def test_launcher_audit_accepts_direct_clang_cl(self):
        database = [
            {
                "file": rf"C:\\work\\DiligentCore\\Graphics\\GraphicsAccessories\\src\\{source}",
                "arguments": [r"C:\\LLVM\\bin\\clang-cl.exe", "/c", source],
            }
            for source in ("ColorConversion.cpp", "DynamicAtlasManager.cpp")
        ]
        self.assertEqual(audit_diligent_launchers(database), [])

    def test_formats_windows_exception_exit_code(self):
        self.assertEqual(format_return_code(-1073741819), "0xC0000005")

    def test_sanitizes_compiler_error_without_leaking_runner_paths(self):
        output = (
            r"C:\a\_work\src\GraphicsAccessories\ColorConversion.cpp(78,9): "
            "error C2065: 'mystery_symbol' is undefined"
        )
        findings = safe_compiler_errors(output, "ColorConversion.cpp")
        self.assertEqual(
            findings,
            ["compiler_error=ColorConversion.cpp:line=78:'mystery_symbol' is undefined"],
        )
        self.assertNotIn("C:\\a\\", " ".join(findings))


if __name__ == "__main__":
    unittest.main()
