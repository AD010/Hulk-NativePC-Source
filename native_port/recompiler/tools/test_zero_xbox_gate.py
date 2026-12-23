import pathlib
import struct
import unittest
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from zero_xbox_gate import (audit_archive_members, audit_executable_bytes,\n                            audit_native_asset_package_bytes)


def minimal_pe(payload=b""):
    image = bytearray(0x200)
    image[:2] = b"MZ"
    struct.pack_into("<I", image, 0x3C, 0x80)
    image[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<H", image, 0x84, 0x8664)
    image[0x100:0x100 + len(payload)] = payload
    return bytes(image)


class ZeroXboxGateTests(unittest.TestCase):
    def test_accepts_clean_amd64_pe(self):
        audit_executable_bytes(minimal_pe())

    def test_rejects_non_pe(self):
        with self.assertRaisesRegex(ValueError, "PE image"):
            audit_executable_bytes(b"not a PE")

    def test_rejects_non_amd64_pe(self):
        image = bytearray(minimal_pe())
        struct.pack_into("<H", image, 0x84, 0x1F0)
        with self.assertRaisesRegex(ValueError, "not AMD64"):
            audit_executable_bytes(image)

    def test_rejects_embedded_guest_resource(self):
        with self.assertRaisesRegex(ValueError, "hulk_pc_guest_image"):
            audit_executable_bytes(minimal_pe(b"HULK_PC_GUEST_IMAGE"))

    def test_rejects_xexrecomp_runtime(self):
        with self.assertRaisesRegex(ValueError, "xexrecomp"):
            audit_executable_bytes(minimal_pe(b"Xbox360XEXRecomp"))

    def test_rejects_xdk_kernel_and_xenos(self):
        for marker in (b"xboxkrnl.exe", b"xam.xex", b"Xenos", b"EDRAM",
                       b"rexruntime.dll", b"rexgpu-xenos.dll"):
            with self.subTest(marker=marker):
                with self.assertRaises(ValueError):
                    audit_executable_bytes(minimal_pe(marker))

    def test_accepts_native_asset_package(self):
        audit_archive_members([
            "incredible_hulk.exe", "models.hpk", "textures.hpk",
            "NATIVEPC-MANIFEST.json",
        ])

    def test_validates_native_asset_package_headers_and_exact_extents(self):
        def make(magic, count=1, payload=b"host"):
            directory = bytes(count * 24)
            return magic + struct.pack("<IIQ", 1, count, len(payload)) + bytes(8) + directory + payload
        audit_native_asset_package_bytes(make(b"HULKMPK1"), b"HULKMPK1")
        audit_native_asset_package_bytes(make(b"HULKTPK1"), b"HULKTPK1")
        with self.assertRaisesRegex(ValueError, "wrong host format"):
            audit_native_asset_package_bytes(make(b"HULKMPK1"), b"HULKTPK1")
        with self.assertRaisesRegex(ValueError, "extent mismatch"):
            audit_native_asset_package_bytes(make(b"HULKMPK1") + b"extra", b"HULKMPK1")

    def test_requires_both_native_asset_packages(self):
        with self.assertRaisesRegex(ValueError, "models.hpk"):
            audit_archive_members(["incredible_hulk.exe", "textures.hpk"])

    def test_rejects_original_xbox_containers(self):
        for name in ("default.xex", "DATA/MODELS.ARC", "INDEX.IND", "disc.iso"):
            with self.subTest(name=name):
                with self.assertRaises(ValueError):
                    audit_archive_members([
                        "incredible_hulk.exe", "models.hpk", "textures.hpk", name,
                    ])

    def test_rejects_case_insensitive_duplicates(self):
        with self.assertRaisesRegex(ValueError, "duplicate"):
            audit_archive_members([
                "incredible_hulk.exe", "models.hpk", "MODELS.HPK", "textures.hpk",
            ])


if __name__ == "__main__":
    unittest.main(verbosity=2)
