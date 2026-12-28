from qa_phase import diagnostics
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

if __name__ == '__main__':
    unittest.main()
