import hashlib
import json
from pathlib import Path
import tempfile
import unittest
import zipfile
from unittest.mock import patch

import extract_verified_hulk_game_data as extractor


class ExtractVerifiedGameDataTests(unittest.TestCase):
    def test_extracts_only_verified_game_files_and_strips_pinned_source_xex(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive = root / "private-game.zip"
            output = root / "assets"
            index = b"pinned USA INDEX fixture"
            xex = b"build-only USA XEX fixture"
            xex_hash = hashlib.sha256(xex).hexdigest()
            manifest = {
                "source_commit": "a" * 40,
                "source_tree": "b" * 40,
                "embedded_guest_sync": False,
                "files_sha256": {"game/default.xex": xex_hash},
            }
            with zipfile.ZipFile(archive, "w") as z:
                z.writestr("build_manifest.json", json.dumps(manifest))
                z.writestr("game/DATA/INDEX.IND", index)
                z.writestr("game/DATA/MAIN.ARC", b"game archive")
                z.writestr("game/default.xex", xex)
                z.writestr("incredible_hulk.exe", b"old exe must not be extracted")
                z.writestr("rexruntime.dll", b"old runtime must not be extracted")
                z.writestr("rexgpu-xenos.dll", b"old Xenos GPU plugin must not be extracted")
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            def verify_sanitized(path, source_sha, source_tree, *, embedded_guest_sync, allow_legacy_runtime=False):
                self.assertEqual(source_sha, "a" * 40)
                self.assertEqual(source_tree, "b" * 40)
                self.assertFalse(embedded_guest_sync)
                self.assertTrue(allow_legacy_runtime)
                with zipfile.ZipFile(path) as sanitized:
                    names = sanitized.namelist()
                    self.assertNotIn("game/default.xex", names)
                    self.assertNotIn(
                        "game/default.xex",
                        json.loads(sanitized.read("build_manifest.json"))["files_sha256"],
                    )
            with patch.object(extractor, "USA_XEX_SHA256", xex_hash), patch.object(
                extractor, "verify_final_release", side_effect=verify_sanitized
            ) as verify:
                count = extractor.extract_game_data(archive, output, digest)
            verify.assert_called_once()
            self.assertEqual(count, 2)
            self.assertEqual((output / "DATA" / "INDEX.IND").read_bytes(), index)
            self.assertEqual((output / "DATA" / "MAIN.ARC").read_bytes(), b"game archive")
            self.assertFalse((output / "default.xex").exists())
            self.assertFalse((output / "incredible_hulk.exe").exists())
            self.assertFalse((output / "rexruntime.dll").exists())
            self.assertFalse((output / "rexgpu-xenos.dll").exists())

    def test_extracts_assets_from_direct_static_runtime_archive(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive = root / "direct-runtime.zip"
            index = b"pinned direct USA index fixture"
            game = b"USA game archive bytes"
            index_hash = hashlib.sha256(index).hexdigest()
            files = {
                "incredible_hulk.exe": b"one direct product executable",
                "incredible_hulk.toml": b"fullscreen = true\n",
                "eor_source/hulk_shader_bank.bin": b"authenticated bank fixture",
                "assets/DATA/INDEX.IND": index,
                "assets/DATA/MAIN.ARC": game,
            }
            manifest = {
                "schema": 1, "source_commit": "a" * 40, "source_tree": "b" * 40,
                "runtime_status": "single_executable_static_xexrecomp_eor_vulkan_candidate",
                "gameplay_certified": False, "assets_files": 2, "usa_index_sha256": index_hash,
                "sha256": {name: hashlib.sha256(payload).hexdigest() for name, payload in files.items()},
            }
            with zipfile.ZipFile(archive, "w") as z:
                for name, payload in files.items():
                    z.writestr(name, payload)
                z.writestr("NATIVEPC-MANIFEST.json", json.dumps(manifest))
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            output = root / "assets"
            # Exercise the production path validator for real assets/ members.
            # A test-only mock could hide a missing or renamed import.
            with patch.object(extractor, "USA_INDEX_SHA256", index_hash):
                count = extractor.extract_game_data(archive, output, digest)
            with zipfile.ZipFile(archive) as verified:
                manifest = json.loads(verified.read("NATIVEPC-MANIFEST.json"))
                self.assertNotIn("NATIVEPC-MANIFEST.json", manifest["sha256"])
            self.assertEqual(count, 2)
            self.assertEqual((output / "DATA" / "INDEX.IND").read_bytes(), index)
            self.assertEqual((output / "DATA" / "MAIN.ARC").read_bytes(), game)
            self.assertFalse((output / "default.xex").exists())

    def test_extracts_verified_legacy_assets_root_and_strips_build_only_xex(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive = root / "legacy-assets.zip"
            output = root / "assets-out"
            index = b"pinned USA index in previous package"
            game = b"original USA ARC bytes"
            xex = b"authenticated build-only USA XEX"
            xex_hash = hashlib.sha256(xex).hexdigest()
            manifest = {
                "source_commit": "c" * 40,
                "source_tree": "d" * 40,
                "embedded_guest_sync": False,
                "files_sha256": {"assets/default.xex": xex_hash},
            }
            with zipfile.ZipFile(archive, "w") as z:
                z.writestr("build_manifest.json", json.dumps(manifest))
                z.writestr("assets/DATA/INDEX.IND", index)
                z.writestr("assets/DATA/MAIN.ARC", game)
                z.writestr("assets/default.xex", xex)
                z.writestr("incredible_hulk.exe", b"old host exe")
                z.writestr("rexruntime.dll", b"old runtime")
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()

            def verify_sanitized(path, source_sha, source_tree, *, embedded_guest_sync, allow_legacy_runtime=False):
                self.assertEqual(source_sha, "c" * 40)
                self.assertEqual(source_tree, "d" * 40)
                self.assertFalse(embedded_guest_sync)
                self.assertTrue(allow_legacy_runtime)
                with zipfile.ZipFile(path) as sanitized:
                    self.assertNotIn("assets/default.xex", sanitized.namelist())
                    clean = json.loads(sanitized.read("build_manifest.json"))
                    self.assertNotIn("assets/default.xex", clean["files_sha256"])

            with patch.object(extractor, "USA_XEX_SHA256", xex_hash), patch.object(
                extractor, "verify_final_release", side_effect=verify_sanitized
            ) as verify:
                count = extractor.extract_game_data(archive, output, digest)
            verify.assert_called_once()
            self.assertEqual(count, 2)
            self.assertEqual((output / "DATA" / "INDEX.IND").read_bytes(), index)
            self.assertEqual((output / "DATA" / "MAIN.ARC").read_bytes(), game)
            self.assertFalse((output / "default.xex").exists())

    def test_extracts_official_windows_data_root_without_renaming_it_to_assets(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive = root / "windows-data.zip"
            output = root / "verified-data"
            index = b"pinned USA INDEX in official Data directory"
            game = b"original USA ARC bytes"
            manifest = {
                "source_commit": "e" * 40,
                "source_tree": "f" * 40,
                "embedded_guest_sync": False,
                "files_sha256": {
                    "Data/DATA/INDEX.IND": hashlib.sha256(index).hexdigest(),
                    "Data/DATA/MAIN.ARC": hashlib.sha256(game).hexdigest(),
                },
            }
            with zipfile.ZipFile(archive, "w") as z:
                z.writestr("build_manifest.json", json.dumps(manifest))
                z.writestr("Data/DATA/INDEX.IND", index)
                z.writestr("Data/DATA/MAIN.ARC", game)
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            with patch.object(extractor, "verify_final_release") as verify:
                count = extractor.extract_game_data(archive, output, digest)
            verify.assert_called_once()
            self.assertTrue(extractor.valid_portable_game_data_name("Data/DATA/INDEX.IND"))
            self.assertEqual(count, 2)
            self.assertEqual((output / "DATA" / "INDEX.IND").read_bytes(), index)
            self.assertEqual((output / "DATA" / "MAIN.ARC").read_bytes(), game)

    def test_rejects_archive_hash_mismatch_before_extraction(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive = root / "private-game.zip"
            with zipfile.ZipFile(archive, "w") as z:
                z.writestr("build_manifest.json", "{}")
            output = root / "assets"
            with self.assertRaisesRegex(ValueError, "GitHub release asset"):
                extractor.extract_game_data(archive, output, "0" * 64)
            self.assertFalse(output.exists())

    def test_rejects_unpinned_xex_in_source_archive(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive = root / "private-game.zip"
            xex = b"not the authenticated USA executable"
            xex_hash = hashlib.sha256(xex).hexdigest()
            manifest = {
                "source_commit": "a" * 40,
                "source_tree": "b" * 40,
                "files_sha256": {"game/default.xex": xex_hash},
            }
            with zipfile.ZipFile(archive, "w") as z:
                z.writestr("build_manifest.json", json.dumps(manifest))
                z.writestr("game/default.xex", xex)
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            output = root / "assets"
            with patch.object(extractor, "USA_XEX_SHA256", "0" * 64):
                with self.assertRaisesRegex(ValueError, "pinned USA build-only XEX"):
                    extractor.extract_game_data(archive, output, digest)
            self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()
