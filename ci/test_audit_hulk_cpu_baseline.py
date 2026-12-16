import unittest
from audit_hulk_cpu_baseline import audit, audit_details, BASELINE

class Baseline(unittest.TestCase):
    def test_safe(self):
        root = "C:/work/hulk"
        entries = [{"file": root+"/src/a.cpp", "command": "clang++ "+BASELINE},
                   {"file": root+"/generated/b.cpp", "arguments": ["clang++","-march=x86-64-v2","-msse4.1"]}]
        self.assertEqual(audit(entries,root),(2,[]))
    def test_reject(self):
        for flag in ["-mavx","-mavx2","-mavx512f","-mfma","-mf16c","/arch:AVX2","-march=native","-march=x86-64-v3"]:
            n, bad = audit([{"file":"/hulk/src/a.cpp","command":"clang++ "+flag}],"/hulk")
            self.assertEqual(n,1)
            self.assertEqual(len(bad),1,flag)
    def test_forwarded_architecture(self):
        root = "/hulk"
        for flag in [
            "-mavx10.1-256", "/clang:-march=haswell",
            "-march znver4", "-Xclang -target-cpu -Xclang haswell",
            "-Xclang -target-feature -Xclang +avx2",
            '-Xclang "-target-feature" -Xclang "+avx512f"',
            "/clang:-mavx10.1-512", "-mcpu=skylake"
        ]:
            self.assertEqual(len(audit([{"file":root+"/src/a.cpp",
                "command":"clang++ "+flag}],root)[1]),1,flag)
        for flag in [
            BASELINE, "/clang:-march=x86-64-v2",
            "-Xclang -target-cpu -Xclang x86-64",
            "-Xclang -target-feature -Xclang -avx",
            "-mtune=haswell"
        ]:
            self.assertEqual(audit([{"file":root+"/src/a.cpp",
                "command":"clang++ "+flag}],root),(1,[]),flag)
    def test_avx2_opt_in_is_scoped_to_diligent_core(self):
        root = "/hulk"
        diligent = root + "/native_port/thirdparty/diligent-core/src/a.cpp"
        game = root + "/native_port/src/game.cpp"
        self.assertEqual(audit([{"file":diligent,"command":"clang++ -mavx2"}],
                               root,allow_diligent_avx2=True),(1,[]))
        self.assertEqual(audit([{"file":diligent,"command":"clang-cl /arch:AVX2"}],
                               root,allow_diligent_avx2=True),(1,[]))
        n,bad = audit([
            {"file":game,"command":"clang++ -mavx2"},
            {"file":diligent,"command":"clang++ -mavx512f"}],
            root,allow_diligent_avx2=True)
        self.assertEqual(n,2)
        self.assertEqual(len(bad),2)
        self.assertIn("-mavx2",bad)
        self.assertIn("-mavx512f",bad)

    def test_vendored(self):
        entries = [{"file":"/hulk/thirdparty/ffmpeg/a.c","command":"clang -mavx2"},
                   {"file":"/hulk/thirdparty/diligent-core/a.cpp","command":"clang++ -mavx2"}]
        self.assertEqual(audit(entries,"/hulk"),(1,["-mavx2"]))
    def test_rejection_details_identify_only_relative_first_party_source(self):
        root = "C:/work/hulk"
        entries = [
            {"file": root+"/native_port/src/eor_native_frame.cpp",
             "command": "clang-cl /arch:AVX2"},
            {"file": root+"/generated/ppc_recomp.13.cpp",
             "command": "clang-cl -march=native"},
            {"file": root+"/thirdparty/ffmpeg/src/avx.c",
             "command": "clang -mavx2"},
        ]
        count, details = audit_details(entries, root)
        self.assertEqual(count, 2)
        self.assertEqual(details, [
            ("native_port/src/eor_native_frame.cpp", "/arch:AVX2"),
            ("generated-guest-source", "-march=native"),
        ])
        self.assertNotIn("C:/work", repr(details))
        self.assertNotIn("ppc_recomp.13.cpp", repr(details))

    def test_empty(self):
        with self.assertRaises(ValueError):
            audit([],"/hulk")
if __name__=="__main__":
    unittest.main()
