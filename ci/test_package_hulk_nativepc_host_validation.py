#!/usr/bin/env python3
"""Regression tests for the private NativePC host-validation ZIP packager."""
from pathlib import Path
import json
import tempfile
import unittest
import zipfile

import package_hulk_nativepc_host_validation as packager


REVISION = "a" * 40
SOURCE_TREE = "b" * 40


class HostValidationPackageTests(unittest.TestCase):
    def make_roots(self, root: Path):
        native = root / "native-build"
        resources = root / "resource-build"
        (native / "lib").mkdir(parents=True)
        (native / "tests").mkdir()
        (resources / "bin").mkdir(parents=True)
        (native / "lib" / "hulk_eor_native_pc_gpu.lib").write_bytes(b"native-gpu-library")
        (native / "tests" / "eor_native_havok_heap_test.exe").write_bytes(b"havok-test-binary")
        (resources / "bin" / "hulk_export_native_models.exe").write_bytes(b"model-exporter")
        (resources / "bin" / "hulk_export_native_textures.exe").write_bytes(b"texture-exporter")
        return native, resources

    def test_packages_and_verifies_only_allowlisted_host_outputs(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            native, resources = self.make_roots(root)
            output = root / "out" / "Hulk-NativePC-Host-Validation.zip"
            packager.package(native, resources, output, REVISION, SOURCE_TREE)
            names = packager.verify_archive(output, REVISION, SOURCE_TREE)
            self.assertIn(packager.MANIFEST, names)
            self.assertIn("native_build/lib/hulk_eor_native_pc_gpu.lib", names)
            self.assertIn("resource_build/bin/hulk_export_native_models.exe", names)
            self.assertFalse(any(name.casefold().endswith((".xex", ".arc", ".ind", ".dll")) for name in names))
            with zipfile.ZipFile(output) as archive:
                manifest = json.loads(archive.read(packager.MANIFEST))
            self.assertEqual(manifest["runtime_status"], "host_validation_only")
            self.assertFalse(manifest["game_executable"])
            self.assertFalse(manifest["gameplay_certified"])
            self.assertEqual(manifest["source_commit"], REVISION)

    def test_rejects_game_executable_in_build_outputs(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            native, resources = self.make_roots(root)
            (native / "incredible_hulk.exe").write_bytes(b"not-a-game")
            with self.assertRaisesRegex(ValueError, "must not contain a game executable"):
                packager.collect_files(native, resources)

    def test_rejects_source_xex_or_original_game_archive_in_build_tree(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            native, resources = self.make_roots(root)
            (native / "default.xex").write_bytes(b"XEX")
            # The XEX is not an allowlisted member and cannot enter the ZIP.
            output = root / "bundle.zip"
            packager.package(native, resources, output, REVISION, SOURCE_TREE)
            with zipfile.ZipFile(output) as archive:
                self.assertNotIn("native_build/default.xex", archive.namelist())

    def test_rejects_invalid_source_provenance(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            native, resources = self.make_roots(root)
            with self.assertRaisesRegex(ValueError, "Invalid source provenance SHA"):
                packager.package(native, resources, root / "bundle.zip", "bad", SOURCE_TREE)

    def test_detects_tampered_archive_content(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            native, resources = self.make_roots(root)
            output = root / "bundle.zip"
            packager.package(native, resources, output, REVISION, SOURCE_TREE)
            altered = root / "altered.zip"
            with zipfile.ZipFile(output) as source, zipfile.ZipFile(altered, "w") as target:
                for name in source.namelist():
                    data = source.read(name)
                    if name == "native_build/lib/hulk_eor_native_pc_gpu.lib":
                        data += b"tamper"
                    target.writestr(name, data)
            with self.assertRaisesRegex(ValueError, "member hash/size mismatch"):
                packager.verify_archive(altered, REVISION, SOURCE_TREE)


if __name__ == "__main__":
    unittest.main(verbosity=2)
