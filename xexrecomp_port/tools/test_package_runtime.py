import hashlib
import json
from pathlib import Path
import tempfile
import unittest
import zipfile
from package_runtime import package

class PackageTests(unittest.TestCase):
    def test_allowlist_and_missing_inputs(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            build, crt, project = (root / n for n in ('build', 'crt', 'project'))
            output = root / 'nativepc-runtime.zip'
            def put(base, names):
                for name in names.split():
                    p = base / name
                    p.parent.mkdir(parents=True, exist_ok=True)
                    p.write_bytes(name.encode())
            put(build, 'HulkXexNative.exe dxcompiler.dll dxil.dll FFmpeg-LICENSE.txt avcodec-62.dll avutil-60.dll swresample-6.dll compiler/clang.exe compiler/lld-link.exe compiler/xex_recomp.exe compiler/LLVM-LICENSE.txt compiler/HulkXexNative.lib compiler/config/game.toml compiler/config/game.overrides compiler/config/game.stubs compiler/xdk/6534/layout.toml compiler/include/cpu/ppc_ops.h compiler/include/cpu/ppc_vmx.h compiler/include/cpu/ppc_context.h compiler/include/freestanding/cstdint HulkXexNative.dll assets/default.xex generated/game/ppc_recomp.0.cpp compiler/work/game/default.xex compiler/work/game/game.obj rexgpu-xenos.dll')
            put(crt, 'msvcp140.dll vcruntime140.dll vcruntime140_1.dll')
            put(project, 'LICENSE.upstream.txt NATIVEPC-RUNTIME-README.txt')
            package(build, crt, project, output, 'a' * 40)
            with zipfile.ZipFile(output) as z:
                names = set(z.namelist())
                self.assertNotIn('HulkXexNative.dll', names)
                self.assertNotIn('rexgpu-xenos.dll', names)
                self.assertFalse(any(n.startswith(('generated/', 'compiler/work/', 'assets/default')) for n in names))
                manifest = json.loads(z.read('NATIVEPC-MANIFEST.json'))
                self.assertEqual(manifest['revision'], 'a' * 40)
                for n, sha in manifest['sha256'].items():
                    self.assertEqual(hashlib.sha256(z.read(n)).hexdigest(), sha)
                self.assertEqual(names, set(manifest['sha256']) | {'assets/', 'NATIVEPC-MANIFEST.json'})
            original = output.read_bytes()
            put(build, 'avcodec-99.dll')
            with self.assertRaises(ValueError): package(build, crt, project, output, 'a' * 40)
            (build / 'avcodec-99.dll').unlink()
            (build / 'compiler/HulkXexNative.lib').unlink()
            with self.assertRaises(ValueError): package(build, crt, project, output, 'a' * 40)
            self.assertEqual(original, output.read_bytes())
            with self.assertRaises(ValueError): package(build, crt, project, output, 'main')

if __name__ == '__main__':
    unittest.main()
