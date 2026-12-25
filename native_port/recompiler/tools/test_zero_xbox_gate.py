import pathlib
import struct
import unittest
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from zero_xbox_gate import (audit_archive_members, audit_executable_bytes,
                            audit_native_asset_package_bytes)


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

    def test_rejects_guest_bridge_and_xex_host_service(self):
        for marker in (
            b"xex_guest_runtime_api",
            b"hulk_eor_guest_bridge",
            b"HulkXexRuntimeInstallHostServicesV1",
            b"default.xex",
        ):
            with self.subTest(marker=marker):
                with self.assertRaises(ValueError):
                    audit_executable_bytes(minimal_pe(marker))

    def test_rejects_xdk_kernel_and_xenos_runtime(self):
        for marker in (b"xboxkrnl.exe", b"xam.xex", b"EDRAM", b"PM4",
                       b"rexruntime.dll", b"rexgpu-xenos.dll"):
            with self.subTest(marker=marker):
                with self.assertRaises(ValueError):
                    audit_executable_bytes(minimal_pe(marker))

    def test_accepts_application_zip_without_converted_hpk_assets(self):
        audit_archive_members([
            "incredible_hulk.exe", "incredible_hulk.toml",
            "NATIVEPC-MANIFEST.json", "eor_offline/HEORMAT2.bin",
        ])

    def test_allows_original_archive_reader_and_xenos_data_decoder_markers(self):
        for marker in (
            b"InstallOriginalEorGameAssetRoot",
            b"FindGraphicsArchives",
            b"eor_native_archive_source",
            b"INDEX.IND",
            b"MODELS.ARC",
            b"TEXTURES.ARC",
            b"TEXSTREAMS.ARC",
            b"Xenos texture storage decoder",
        ):
            with self.subTest(marker=marker):
                audit_executable_bytes(minimal_pe(marker))

    def test_validates_native_asset_package_directory_and_payload_crcs(self):
        import zlib
        def make(magic, hash_value=1, payload=b"host"):
            directory = struct.pack("<IIQQ", hash_value, zlib.crc32(payload), 56, len(payload))
            header = magic + struct.pack("<IIIIII", 1, 32, 1, 24, zlib.crc32(directory), 0)
            return header + directory + payload

        for magic in (b"HULKMPK1", b"HULKTPK1"):
            audit_native_asset_package_bytes(make(magic), magic)

        bad_dir = bytearray(make(b"HULKMPK1"))
        bad_dir[24] ^= 1
        with self.assertRaisesRegex(ValueError, "directory CRC"):
            audit_native_asset_package_bytes(bad_dir, b"HULKMPK1")

        bad_payload = bytearray(make(b"HULKTPK1"))
        bad_payload[-1] ^= 1
        with self.assertRaisesRegex(ValueError, "payload CRC"):
            audit_native_asset_package_bytes(bad_payload, b"HULKTPK1")

        bad_range = bytearray(make(b"HULKMPK1"))
        struct.pack_into("<Q", bad_range, 40, 0xFFFFFFFFFFFFFFFF)
        directory = bytes(bad_range[32:56])
        struct.pack_into("<I", bad_range, 24, zlib.crc32(directory))
        with self.assertRaisesRegex(ValueError, "range"):
            audit_native_asset_package_bytes(bad_range, b"HULKMPK1")

        with self.assertRaisesRegex(ValueError, "wrong host format"):
            audit_native_asset_package_bytes(make(b"HULKMPK1"), b"HULKTPK1")
        with self.assertRaisesRegex(ValueError, "trailing/unindexed"):
            audit_native_asset_package_bytes(make(b"HULKMPK1") + b"x", b"HULKMPK1")

    def test_rejects_original_xbox_containers(self):
        for name in ("default.xex", "DATA/MODELS.ARC", "INDEX.IND", "disc.iso"):
            with self.subTest(name=name):
                with self.assertRaises(ValueError):
                    audit_archive_members([
                        "incredible_hulk.exe", "incredible_hulk.toml", name,
                    ])

    def test_rejects_case_insensitive_duplicates(self):
        with self.assertRaisesRegex(ValueError, "duplicate"):
            audit_archive_members([
                "incredible_hulk.exe", "INcredible_hulk.exe",
            ])


if __name__ == "__main__":
    unittest.main(verbosity=2)
