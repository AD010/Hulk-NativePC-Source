from qa_phase import diagnostics, configure_diagnostics
import unittest

class Diagnostics(unittest.TestCase):
    def test_public_source_and_no_private_lines(self):
        log = "\n".join([
            r"D:\a\repo\out\_deps\sdk-src\runtime\gpu\vulkan.cpp:123:4: error: use of undeclared identifier 'sample'",
            r"D:\a\repo\out\_deps\sdk-src\runtime\gpu\vulkan.cpp:123:4: error: use of undeclared identifier 'sample'",
            r"D:\a\repo\generated\game\ppc_recomp.0.cpp:9:1: error: private text",
            r"D:\a\repo\generated\runtime\gpu\vulkan.cpp:2:3: error: use of undeclared identifier 'private'",
            r"D:\a\repo\src\game\tu1_hooks.cpp:6:2: error: use of undeclared identifier '__imp__sub_12345678'",
            r"D:\a\repo\src\common\game_info.cpp:8:2: error: no member named 'title' in 'app::GameInfo'",
            "    private source excerpt",
            "lld-link: error: private unresolved symbol",
        ])
        self.assertEqual(list(diagnostics(log)), [
            "runtime/gpu/vulkan.cpp:123:4: error: use of undeclared identifier 'sample'",
            "src/game/tu1_hooks.cpp:6:2: error: compiler diagnostic withheld; see private log",
            "src/common/game_info.cpp:8:2: error: no member named 'title' in 'app::GameInfo'",
        ])
    def test_limit_and_paths(self):
        self.assertEqual(list(diagnostics("runtime/../assets/private.cpp:1:2: error: expected x")), [])
        for root in ('generated', 'assets', 'private-codegen-probe'):
            self.assertEqual(list(diagnostics(f'C:/work/{root}/runtime/gpu/vulkan.cpp:1:2: error: expected x')), [])
        self.assertEqual(len(list(diagnostics("\n".join(f"runtime/gpu/vulkan.cpp:{i}:2: error: expected x" for i in range(1, 99))))),30)


    def test_configure_errors_are_bounded_and_redacted(self):
        log = "\\n".join([
            r"C:\\runner\\xexrecomp_port\\CMakeLists.txt:88 (message):",
            "  No CMAKE_CXX_COMPILER could be found.",
            "  source: D:\\\\a\\\\repo\\\\xexrecomp_port\\\\assets\\\\default.xex",
            "  private symbol sub_82123456 and token SECRET",
            "",
            "CMake Error at C:/runner/_deps/cmake/FindSDL3.cmake:20 (find_package):",
            "  Could NOT find SDL3 (missing: SDL3_DIR SDL3_CONFIG)",
            "",
            r"D:\\runner\\generated\\ppc_recomp.0.cpp:1:2: error: private PPC body"
        ])
        result = configure_diagnostics(log)
        joined = "\\n".join(result)
        self.assertTrue(any("No CMAKE_CXX_COMPILER could be found" in x for x in result))
        self.assertTrue(any("Could NOT find SDL3" in x for x in result))
        self.assertNotIn("default.xex", joined)
        self.assertNotIn("sub_82123456", joined)
        self.assertNotIn("SECRET", joined)
        self.assertNotIn("ppc_recomp", joined)
        self.assertNotIn("C:\\\\runner", joined)
        self.assertLessEqual(len(result), 24)

if __name__ == '__main__':
    unittest.main()
