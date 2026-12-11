import hashlib
import json
from pathlib import Path
import tempfile
import unittest
import zipfile

from package_runtime import package


class PackageTests(unittest.TestCase):
    def test_release_target_and_cpu_isa_are_portable(self):
        root = Path(__file__).resolve().parents[1]
        cmake = (root / "CMakeLists.txt").read_text(encoding="utf-8")
        game_info = (root / "src/common/game_info.cpp").read_text(encoding="utf-8")
        game_config = (root / "config/game.toml").read_text(encoding="utf-8")
        self.assertIn("target_compile_options(Hulk_code PRIVATE -march=x86-64-v3)", cmake)
        self.assertIn('.images = {{"default.xex", "Hulk"}}', game_info)
        self.assertIn('library = "Hulk.dll"', game_config)
        self.assertNotIn('library = "HulkXexNative.dll"', game_config)

    def test_standalone_allowlist_and_manifest(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            build, crt, project = (root / n for n in ("build", "crt", "project"))
            output = root / "standalone.zip"

            def put(base, names):
                for name in names.split():
                    path = base / name
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_bytes(name.encode())

            put(build, (
                "Hulk.exe Hulk.dll dxcompiler.dll dxil.dll FFmpeg-LICENSE.txt "
                "avcodec-62.dll avutil-60.dll swresample-6.dll "
                "compiler/clang.exe compiler/lld-link.exe compiler/xex_recomp.exe "
                "compiler/config/game.toml compiler/include/cpu/ppc_ops.h "
                "HulkXexNative.exe HulkXexNative.dll HulkXexNative.lib "
                "assets/default.xex generated/game/ppc_recomp.0.cpp "
                "compiler/work/game/default.xex compiler/work/game/game.obj rexgpu-xenos.dll"
            ))
            put(crt, "msvcp140.dll vcruntime140.dll vcruntime140_1.dll")
            put(project, "LICENSE.upstream.txt NATIVEPC-RUNTIME-README.txt")

            package(build, crt, project, output, "a" * 40, "B" * 64)
            with zipfile.ZipFile(output) as archive:
                names = set(archive.namelist())
                self.assertIn("Hulk.exe", names)
                self.assertIn("Hulk.dll", names)
                self.assertNotIn("HulkXexNative.exe", names)
                self.assertNotIn("HulkXexNative.dll", names)
                self.assertNotIn("rexgpu-xenos.dll", names)
                self.assertFalse(any(n.startswith(("compiler/", "generated/")) for n in names))
                self.assertEqual(names & {"assets/"}, {"assets/"})
                manifest = json.loads(archive.read("NATIVEPC-MANIFEST.json"))
                self.assertEqual(manifest["revision"], "a" * 40)
                self.assertEqual(manifest["executable"], "Hulk.exe")
                self.assertEqual(manifest["game_code"], "Hulk.dll")
                self.assertEqual(manifest["authenticated_input"]["sha256"], "b" * 64)
                self.assertEqual(manifest["game_code_mode"], "prebuilt-only; no end-user compiler")
                self.assertEqual(manifest["cpu_baseline"], "x86-64-v3 (AVX2)")
                for name, digest in manifest["sha256"].items():
                    self.assertEqual(hashlib.sha256(archive.read(name)).hexdigest(), digest)
                self.assertEqual(names, set(manifest["sha256"]) | {"assets/", "NATIVEPC-MANIFEST.json"})

            original = output.read_bytes()
            put(build, "avcodec-99.dll")
            with self.assertRaises(ValueError):
                package(build, crt, project, output, "a" * 40, "b" * 64)
            (build / "avcodec-99.dll").unlink()
            (build / "Hulk.dll").unlink()
            with self.assertRaises(ValueError):
                package(build, crt, project, output, "a" * 40, "b" * 64)
            self.assertEqual(original, output.read_bytes())
            with self.assertRaises(ValueError):
                package(build, crt, project, output, "main", "b" * 64)
            with self.assertRaises(ValueError):
                package(build, crt, project, output, "a" * 40, "not-a-sha256")


if __name__ == "__main__":
    unittest.main()
