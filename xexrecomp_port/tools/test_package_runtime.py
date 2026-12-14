import hashlib
import json
from pathlib import Path
import tempfile
import unittest
import zipfile
from unittest.mock import patch

import package_runtime
from package_runtime import package


class PackageTests(unittest.TestCase):
    def test_static_single_executable_allowlist_and_forbidden_sidecars(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            build, crt, project = (root / n for n in ('build', 'crt', 'project'))
            output = root / 'nativepc-runtime.zip'
            eor_source = root / 'eor_source'
            eor_source.mkdir()
            source_payloads = {name: ('bank-' + name).encode() for name in (
                'hulk_shader_bank.bin', 'HEORMAT2.bin', 'HEORREF1.bin',
                'HEORSMP1.bin', 'HEORVRT1.bin', 'HEORCND1.bin', 'HEORPCU1.bin')}
            for name, payload in source_payloads.items():
                (eor_source / name).write_bytes(payload)
            source_inventory = {name: (len(payload), hashlib.sha256(payload).hexdigest())
                                for name, payload in source_payloads.items()}
            patcher = patch.dict(package_runtime.EOR_SOURCE_FILES, source_inventory, clear=True)
            patcher.start()
            self.addCleanup(patcher.stop)

            def put(base, names):
                for name in names.split():
                    path = base / name
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_bytes(name.encode())

            put(build, (
                'HulkXexNative.exe dxcompiler.dll dxil.dll FFmpeg-LICENSE.txt '
                'avcodec-62.dll avutil-60.dll swresample-6.dll '
                'assets/default.xex generated/game/ppc_recomp.0.cpp '
                'compiler/clang.exe compiler/xex_recomp.exe'
            ))
            put(crt, 'msvcp140.dll vcruntime140.dll vcruntime140_1.dll')
            put(project, 'LICENSE.upstream.txt NATIVEPC-RUNTIME-README.txt')

            # Every obsolete sidecar is independently rejected, not merely
            # excluded from the ZIP allowlist.
            for sidecar in (
                'HulkXexNative.dll', 'HulkXexNative_code.dll',
                'HulkXexNative.lib', 'rexruntime.dll', 'rexgpu-xenos.dll',
            ):
                put(build, sidecar)
                with self.assertRaisesRegex(ValueError, 'forbidden sidecars'):
                    package(build, crt, project, output, 'a' * 40, eor_source)
                (build / sidecar).unlink()

            package(build, crt, project, output, 'a' * 40, eor_source)
            with zipfile.ZipFile(output) as archive:
                names = set(archive.namelist())
                self.assertNotIn('HulkXexNative.dll', names)
                self.assertNotIn('rexgpu-xenos.dll', names)
                self.assertTrue(all(('eor_source/' + name) in names for name in source_payloads))
                self.assertFalse(any(n.startswith(('generated/', 'compiler/', 'assets/default')) for n in names))
                manifest = json.loads(archive.read('NATIVEPC-MANIFEST.json'))
                self.assertEqual(manifest['revision'], 'a' * 40)
                self.assertIn('linked EoR Vulkan host', manifest['status'])
                for name, digest in manifest['sha256'].items():
                    self.assertEqual(hashlib.sha256(archive.read(name)).hexdigest(), digest)
                self.assertEqual(names, set(manifest['sha256']) | {'assets/', 'NATIVEPC-MANIFEST.json'})

            original = output.read_bytes()
            put(build, 'avcodec-99.dll')
            with self.assertRaisesRegex(ValueError, 'exactly one avcodec'):
                package(build, crt, project, output, 'a' * 40, eor_source)
            (build / 'avcodec-99.dll').unlink()
            (crt / 'vcruntime140_1.dll').unlink()
            with self.assertRaises(ValueError):
                package(build, crt, project, output, 'a' * 40, eor_source)
            self.assertEqual(original, output.read_bytes())
            with self.assertRaises(ValueError):
                package(build, crt, project, output, 'main', eor_source)


if __name__ == '__main__':
    unittest.main()
