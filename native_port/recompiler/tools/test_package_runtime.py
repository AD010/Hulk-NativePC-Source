import hashlib
import json
import struct
from pathlib import Path
import tempfile
import unittest
import zipfile
from unittest.mock import patch

import package_runtime
from package_runtime import package, verify_archive




def synthetic_pe_with_guest_image(resource_id=101, payload=None):
    if payload is None:
        payload = b'HULKPC01' + struct.pack('<I', 1) + b'a' * 40 + b'guest-image-payload'
    image = bytearray(0x700)
    image[:2] = b'MZ'
    struct.pack_into('<I', image, 0x3C, 0x80)
    image[0x80:0x84] = b'PE\0\0'
    coff = 0x84
    struct.pack_into('<HHIIIHH', image, coff, 0x8664, 1, 0, 0, 0, 0xF0, 0x22)
    optional = coff + 20
    struct.pack_into('<H', image, optional, 0x20B)
    struct.pack_into('<I', image, optional + 56, 0x3000)
    struct.pack_into('<I', image, optional + 60, 0x200)
    struct.pack_into('<I', image, optional + 108, 16)
    struct.pack_into('<II', image, optional + 112 + 2 * 8, 0x2000, 0x500)

    section = optional + 0xF0
    struct.pack_into('<8sIIIIIIHHI', image, section, b'.rsrc\0\0\0',
                     0x500, 0x2000, 0x500, 0x200, 0, 0, 0, 0, 0x40000040)

    root = 0x200
    struct.pack_into('<IIHHHH', image, root, 0, 0, 0, 0, 1, 0)
    struct.pack_into('<II', image, root + 16, 0x80000080, 0x80000020)
    struct.pack_into('<IIHHHH', image, root + 0x20, 0, 0, 0, 0, 0, 1)
    struct.pack_into('<II', image, root + 0x30, resource_id, 0x80000040)
    struct.pack_into('<IIHHHH', image, root + 0x40, 0, 0, 0, 0, 0, 1)
    struct.pack_into('<II', image, root + 0x50, 0, 0x60)
    struct.pack_into('<IIII', image, root + 0x60, 0x2100, len(payload), 0, 0)

    type_bytes = b'HULK_PC_GUEST_IMAGE'.decode('ascii').encode('utf-16le')
    struct.pack_into('<H', image, root + 0x80, len(type_bytes) // 2)
    image[root + 0x82:root + 0x82 + len(type_bytes)] = type_bytes
    image[root + 0x100:root + 0x100 + len(payload)] = payload
    return bytes(image)

class PackageTests(unittest.TestCase):
    def test_static_single_executable_allowlist_and_forbidden_sidecars(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            build, crt = (root / n for n in ('build', 'crt'))
            project = root / 'native_port' / 'recompiler'
            output = root / 'nativepc-runtime.zip'
            eor_offline = root / 'eor_offline'
            eor_offline.mkdir()
            source_payloads = {name: ('bank-' + name).encode() for name in (
                'hulk_shader_bank.bin', 'HEORMAT2.bin', 'HEORREF1.bin',
                'HEORSMP1.bin', 'HEORVRT1.bin', 'HEORCND1.bin', 'HEORPCU1.bin')}
            for name, payload in source_payloads.items():
                (eor_offline / name).write_bytes(payload)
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
                'dxcompiler.dll dxil.dll FFmpeg-LICENSE.txt '
                'avcodec-62.dll avutil-60.dll swresample-6.dll '
                'generated/game/ppc_recomp.0.cpp compiler/clang.exe compiler/xex_recomp.exe'
            ))
            executable = build / 'incredible_hulk.exe'
            valid_executable = synthetic_pe_with_guest_image()
            executable.write_bytes(valid_executable)
            package_runtime.verify_embedded_guest_image_resource(valid_executable)
            for invalid_executable in (
                synthetic_pe_with_guest_image(resource_id=102),
                synthetic_pe_with_guest_image(payload=b'not-a-guest-image'),
            ):
                executable.write_bytes(invalid_executable)
                with self.assertRaises(ValueError):
                    package_runtime.verify_embedded_guest_image_resource(invalid_executable)
            executable.write_bytes(valid_executable)
            put(crt, 'msvcp140.dll msvcp140_atomic_wait.dll vcruntime140.dll vcruntime140_1.dll')
            put(project, 'LICENSE.upstream.txt NATIVEPC-RUNTIME-README.txt')
            native = root / 'native_port'
            native.mkdir(parents=True, exist_ok=True)
            (native / 'incredible_hulk.toml').write_text(
                'fullscreen = true\nfullscreen_exclusive = false\n'
                'window_width = 0\nwindow_height = 0\n'
                'hulk_guest_swap_fps_cap = 0\nvsync = false\n', encoding='utf-8')

            # The installed runtime must not contain or depend on any case variant of XEX/XBE.
            for image_name in ('assets/default.xex', 'assets/DEFAULT.XEX', 'assets/game.XBE'):
                put(build, image_name)
                with self.assertRaisesRegex(ValueError, 'game image files'):
                    package(build, crt, project, output, 'a' * 40, 'b' * 40, eor_offline)
                (build / image_name).unlink()

            # Every obsolete sidecar is independently rejected, not merely
            # excluded from the ZIP allowlist.
            for sidecar in (
                'HulkXexNative.exe', 'HulkXexNative.dll', 'HulkXexNative_code.dll',
                'HulkXexNative.lib', 'incredible_hulk.dll', 'rexruntime.dll', 'rexgpu-xenos.dll',
            ):
                put(build, sidecar)
                with self.assertRaisesRegex(ValueError, 'forbidden sidecars'):
                    package(build, crt, project, output, 'a' * 40, 'b' * 40, eor_offline)
                (build / sidecar).unlink()

            package(build, crt, project, output, 'a' * 40, 'b' * 40, eor_offline)
            with zipfile.ZipFile(output) as archive:
                names = set(archive.namelist())
                self.assertIn('incredible_hulk.exe', names)
                self.assertNotIn('HulkXexNative.exe', names)
                self.assertNotIn('HulkXexNative.dll', names)
                self.assertIn('msvcp140_atomic_wait.dll', names)
                self.assertIn('incredible_hulk.toml', names)
                self.assertIn('hulk_guest_swap_fps_cap = 0', archive.read('incredible_hulk.toml').decode('utf-8'))
                self.assertNotIn('rexgpu-xenos.dll', names)
                self.assertTrue(all(('eor_offline/' + name) in names for name in source_payloads))
                self.assertFalse(any(n.casefold().startswith(('data/', 'assets/')) for n in names))
                self.assertFalse(any(n.casefold().endswith(('.xex','.xbe','.iso','.xiso')) for n in names))
                self.assertFalse(any(n.startswith(('generated/', 'compiler/')) for n in names))
                manifest = json.loads(archive.read('NATIVEPC-MANIFEST.json'))
                self.assertEqual(manifest['source_commit'], 'a' * 40)
                self.assertEqual(manifest['source_tree'], 'b' * 40)
                self.assertFalse(manifest['gameplay_certified'])
                self.assertEqual(manifest['runtime_status'], 'single_executable_static_xexrecomp_eor_vulkan_candidate_no_bundled_xbox_data')
                self.assertNotIn('assets_files', manifest)
                self.assertNotIn('usa_index_sha256', manifest)
                for name, digest in manifest['sha256'].items():
                    self.assertEqual(hashlib.sha256(archive.read(name)).hexdigest(), digest)
                expected_names = set(manifest['sha256']) | {'NATIVEPC-MANIFEST.json'}
                self.assertEqual(names, expected_names)

            verify_archive(output, 'a' * 40, 'b' * 40)
            with zipfile.ZipFile(output) as archive:
                manifest = json.loads(archive.read('NATIVEPC-MANIFEST.json'))
                self.assertNotIn('NATIVEPC-MANIFEST.json', manifest['sha256'])
            with self.assertRaisesRegex(ValueError, 'provenance/status'):
                verify_archive(output, 'c' * 40, 'b' * 40)
            original = output.read_bytes()
            put(build, 'avcodec-99.dll')
            with self.assertRaisesRegex(ValueError, 'exactly one avcodec'):
                package(build, crt, project, output, 'a' * 40, 'b' * 40, eor_offline)
            (build / 'avcodec-99.dll').unlink()
            (crt / 'msvcp140_atomic_wait.dll').unlink()
            with self.assertRaises(ValueError):
                package(build, crt, project, output, 'a' * 40, 'b' * 40, eor_offline)
            (crt / 'msvcp140_atomic_wait.dll').write_bytes(b'msvcp140_atomic_wait.dll')
            (crt / 'vcruntime140_1.dll').unlink()
            with self.assertRaises(ValueError):
                package(build, crt, project, output, 'a' * 40, 'b' * 40, eor_offline)
            self.assertEqual(original, output.read_bytes())
            with self.assertRaises(ValueError):
                package(build, crt, project, output, 'main', 'b' * 40, eor_offline)


if __name__ == '__main__':
    unittest.main()
