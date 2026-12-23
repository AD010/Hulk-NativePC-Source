import hashlib
import json
from pathlib import Path
import struct
import tempfile
import unittest
import zipfile
from unittest.mock import patch

import package_runtime
from package_runtime import package, verify_archive
from zero_xbox_gate import (audit_archive_members, audit_executable_bytes,
                            audit_native_asset_package_bytes)


def synthetic_amd64_pe(payload=b""):
    image = bytearray(0x200)
    image[:2] = b"MZ"
    struct.pack_into("<I", image, 0x3C, 0x80)
    image[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<H", image, 0x84, 0x8664)
    image[0x100:0x100 + len(payload)] = payload
    return bytes(image)


def synthetic_asset_package(magic):
    import zlib
    payload = b"host"
    directory = struct.pack("<IIQQ", 1, zlib.crc32(payload), 56, len(payload))
    header = magic + struct.pack("<IIIIII", 1, 32, 1, 24, zlib.crc32(directory), 0)
    return header + directory + payload


class PackageTests(unittest.TestCase):
    def test_executable_gate_rejects_guest_and_platform_layers(self):
        for payload in (
            b"HULK_PC_GUEST_IMAGE",
            b"HULKPC01",
            b"Xbox360XEXRecomp",
            b"xboxkrnl.exe",
            b"xam.xex",
            b"Xenos EDRAM PM4",
            b"rexruntime.dll",
        ):
            with self.subTest(payload=payload):
                with self.assertRaises(ValueError):
                    audit_executable_bytes(synthetic_amd64_pe(payload))

    def test_package_gate_requires_native_asset_packages(self):
        with self.assertRaisesRegex(ValueError, "models.hpk"):
            audit_archive_members(["incredible_hulk.exe", "textures.hpk"])

    def test_package_gate_rejects_xbox_containers_and_duplicates(self):
        for name in ("default.xex", "DATA/MODELS.ARC", "INDEX.IND", "disc.iso"):
            with self.subTest(name=name):
                with self.assertRaises(ValueError):
                    audit_archive_members([
                        "incredible_hulk.exe", "models.hpk", "textures.hpk", name,
                    ])
        with self.assertRaisesRegex(ValueError, "duplicate"):
            audit_archive_members([
                "incredible_hulk.exe", "models.hpk", "MODELS.HPK", "textures.hpk",
            ])

    def test_static_win64_package_contains_only_host_assets_and_passes_manifest(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            build, crt = (root / n for n in ("build", "crt"))
            project = root / "native_port" / "recompiler"
            output = root / "nativepc-runtime.zip"
            eor_offline = root / "eor_offline"
            eor_offline.mkdir()

            source_payloads = {name: ("bank-" + name).encode() for name in (
                "hulk_shader_bank.bin", "HEORMAT2.bin", "HEORREF1.bin",
                "HEORSMP1.bin", "HEORVRT1.bin", "HEORCND1.bin", "HEORPCU1.bin")}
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
                "dxcompiler.dll dxil.dll FFmpeg-LICENSE.txt "
                "avcodec-62.dll avutil-60.dll swresample-6.dll"
            ))
            (build / "models.hpk").write_bytes(synthetic_asset_package(b"HULKMPK1"))
            (build / "textures.hpk").write_bytes(synthetic_asset_package(b"HULKTPK1"))
            (build / "incredible_hulk.exe").write_bytes(synthetic_amd64_pe())
            put(crt, "msvcp140.dll msvcp140_atomic_wait.dll vcruntime140.dll vcruntime140_1.dll")
            put(project, "LICENSE.upstream.txt NATIVEPC-RUNTIME-README.txt")
            native = root / "native_port"
            native.mkdir(parents=True, exist_ok=True)
            (native / "incredible_hulk.toml").write_text(
                "fullscreen = true\nfullscreen_exclusive = false\n"
                "window_width = 0\nwindow_height = 0\nvsync = false\n", encoding="utf-8")

            package(build, crt, project, output, "a" * 40, "b" * 40, eor_offline)
            with zipfile.ZipFile(output) as archive:
                names = set(archive.namelist())
                self.assertIn("models.hpk", names)
                self.assertIn("textures.hpk", names)
                self.assertIn("incredible_hulk.exe", names)
                self.assertFalse(any(
                    Path(name).suffix.casefold() in {".xex", ".xbe", ".iso", ".xiso", ".arc", ".ind"}
                    for name in names
                ))
                manifest = json.loads(archive.read("NATIVEPC-MANIFEST.json"))
                self.assertEqual(manifest["source_commit"], "a" * 40)
                self.assertEqual(manifest["source_tree"], "b" * 40)
                self.assertFalse(manifest["gameplay_certified"])
                self.assertEqual(manifest["runtime_status"], "zero_xbox_native_win64_candidate")
                self.assertEqual(
                    set(manifest["sha256"]),
                    names - {"NATIVEPC-MANIFEST.json"},
                )
                for name, digest in manifest["sha256"].items():
                    self.assertEqual(hashlib.sha256(archive.read(name)).hexdigest(), digest)

            verify_archive(output, "a" * 40, "b" * 40)
            with self.assertRaisesRegex(ValueError, "provenance/status"):
                verify_archive(output, "c" * 40, "b" * 40)

    def test_package_refuses_guest_executable_before_release_assembly(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            build = root / "build"
            build.mkdir()
            exe = build / "incredible_hulk.exe"
            exe.write_bytes(synthetic_amd64_pe(b"HULK_PC_GUEST_IMAGE"))
            with self.assertRaisesRegex(ValueError, "hulk_pc_guest_image"):
                package(
                    build, root / "crt", root / "project", root / "output.zip",
                    "a" * 40, "b" * 40, root / "eor",
                )


if __name__ == "__main__":
    unittest.main(verbosity=2)
