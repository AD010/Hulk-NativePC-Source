import hashlib
import json
from pathlib import Path
import tempfile
import unittest
import zipfile
from unittest.mock import patch

import extract_verified_hulk_game_data as extractor


class ExtractVerifiedGameDataTests(unittest.TestCase):
    def _source_zip(self, root, data_root="game", include_xex=True, extra_members=None):
        archive = root / "private-game.zip"
        index = b"pinned USA INDEX fixture"
        game = b"original USA ARC fixture"
        xex = b"authenticated build-only USA XEX fixture"
        members = {
            f"{data_root}/DATA/INDEX.IND": index,
            f"{data_root}/DATA/MAIN.ARC": game,
        }
        if include_xex:
            members[f"{data_root}/default.xex"] = xex
        if extra_members:
            members.update(extra_members)
        fingerprints = {name: hashlib.sha256(data).hexdigest()
                        for name, data in members.items()}
        manifest = {
            "source_commit": "a" * 40,
            "source_tree": "b" * 40,
            "embedded_guest_sync": False,
            "files_sha256": fingerprints,
        }
        with zipfile.ZipFile(archive, "w") as z:
            z.writestr("build_manifest.json", json.dumps(manifest))
            for name, data in members.items():
                z.writestr(name, data)
            # Runtime content is deliberately irrelevant to USA Data recovery.
            z.writestr("incredible_hulk.exe", b"old host")
            z.writestr("rexruntime.dll", b"legacy CPU runtime")
            z.writestr("rexgpu-xenos.dll", b"legacy GPU runtime")
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        return archive, digest, index, game

    def _direct_runtime_zip(self, root, data_root="assets"):
        archive = root / "direct-runtime.zip"
        index = b"pinned USA INDEX fixture for a legacy direct runtime"
        game = b"original USA ARC fixture from a prior package"
        members = {
            "incredible_hulk.exe": b"old executable; never extracted",
            "incredible_hulk.toml": b"old configuration; never extracted",
            "rexruntime.dll": b"retired runtime; never extracted",
            "rexgpu-xenos.dll": b"retired GPU plugin; never extracted",
            f"{data_root}/DATA/INDEX.IND": index,
            f"{data_root}/DATA/MAIN.ARC": game,
        }
        manifest = {
            "schema": 1,
            "source_commit": "c" * 40,
            "source_tree": "d" * 40,
            "runtime_status": "legacy_runtime_candidate_from_before_the_current_build",
            "gameplay_certified": False,
            "assets_files": 2,
            "usa_index_sha256": hashlib.sha256(index).hexdigest(),
            "sha256": {name: hashlib.sha256(data).hexdigest()
                       for name, data in members.items()},
        }
        with zipfile.ZipFile(archive, "w") as z:
            for name, data in members.items():
                z.writestr(name, data)
            z.writestr("NATIVEPC-MANIFEST.json", json.dumps(manifest))
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        return archive, digest, index, game

    def test_recovers_verified_data_from_legacy_direct_zip_without_runtime_acceptance(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive, digest, index, game = self._direct_runtime_zip(root)
            output = root / "Data-out"
            with patch.object(extractor, "USA_INDEX_SHA256", hashlib.sha256(index).hexdigest()):
                count = extractor.extract_game_data(archive, output, digest)
            self.assertEqual(count, 2)
            self.assertEqual((output / "DATA" / "INDEX.IND").read_bytes(), index)
            self.assertEqual((output / "DATA" / "MAIN.ARC").read_bytes(), game)
            for name in ("incredible_hulk.exe", "incredible_hulk.toml",
                         "rexruntime.dll", "rexgpu-xenos.dll"):
                self.assertFalse((output / name).exists())

    def test_recovers_only_authenticated_data_and_strips_build_xex_and_legacy_dlls(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive, digest, index, game = self._source_zip(root)
            output = root / "Data"
            with patch.object(extractor, "USA_XEX_SHA256",
                              hashlib.sha256(b"authenticated build-only USA XEX fixture").hexdigest()), \
                 patch.object(extractor, "USA_INDEX_SHA256", hashlib.sha256(index).hexdigest()):
                count = extractor.extract_game_data(archive, output, digest)
            self.assertEqual(count, 2)
            self.assertEqual((output / "DATA" / "INDEX.IND").read_bytes(), index)
            self.assertEqual((output / "DATA" / "MAIN.ARC").read_bytes(), game)
            self.assertFalse((output / "default.xex").exists())
            self.assertFalse((output / "incredible_hulk.exe").exists())
            self.assertFalse((output / "rexruntime.dll").exists())
            self.assertFalse((output / "rexgpu-xenos.dll").exists())

    def test_accepts_legacy_assets_root_without_validating_old_runtime_config(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive, digest, index, game = self._source_zip(root, "assets")
            output = root / "Data"
            with patch.object(extractor, "USA_XEX_SHA256",
                              hashlib.sha256(b"authenticated build-only USA XEX fixture").hexdigest()), \
                 patch.object(extractor, "USA_INDEX_SHA256", hashlib.sha256(index).hexdigest()):
                count = extractor.extract_game_data(archive, output, digest)
            self.assertEqual(count, 2)
            self.assertEqual((output / "DATA" / "INDEX.IND").read_bytes(), index)
            self.assertEqual((output / "DATA" / "MAIN.ARC").read_bytes(), game)

    def test_accepts_official_windows_data_root(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive, digest, index, game = self._source_zip(root, "Data", include_xex=False)
            output = root / "Data-out"
            with patch.object(extractor, "USA_INDEX_SHA256", hashlib.sha256(index).hexdigest()):
                count = extractor.extract_game_data(archive, output, digest)
            self.assertEqual(count, 2)
            self.assertEqual((output / "DATA" / "INDEX.IND").read_bytes(), index)
            self.assertEqual((output / "DATA" / "MAIN.ARC").read_bytes(), game)

    def test_rejects_archive_hash_mismatch_before_extraction(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive, _, _, _ = self._source_zip(root)
            output = root / "out"
            with self.assertRaisesRegex(ValueError, "GitHub release asset"):
                extractor.extract_game_data(archive, output, "0" * 64)
            self.assertFalse(output.exists())

    def test_rejects_unpinned_xex(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive, digest, index, _ = self._source_zip(root)
            output = root / "out"
            with patch.object(extractor, "USA_XEX_SHA256", "0" * 64), \
                 patch.object(extractor, "USA_INDEX_SHA256", hashlib.sha256(index).hexdigest()):
                with self.assertRaisesRegex(ValueError, "pinned USA build-only XEX"):
                    extractor.extract_game_data(archive, output, digest)
            self.assertFalse(output.exists())

    def test_rejects_modified_data_even_when_archive_digest_is_updated(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive, _, index, _ = self._source_zip(root, include_xex=False)
            with zipfile.ZipFile(archive, "a") as z:
                z.writestr("game/DATA/MAIN.ARC", b"tampered")
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            output = root / "out"
            with patch.object(extractor, "USA_INDEX_SHA256", hashlib.sha256(index).hexdigest()):
                with self.assertRaisesRegex(ValueError, "duplicate case-insensitive paths|data tree and manifest inventory differ|fingerprint mismatch"):
                    extractor.extract_game_data(archive, output, digest)
            self.assertFalse(output.exists())

    def test_recovers_only_index_authenticated_root_from_mixed_game_data_roots(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive, _, index, game = self._source_zip(
                root, extra_members={"assets/DATA/OTHER.ARC": b"unrelated legacy tree"}
            )
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            output = root / "out"
            with patch.object(extractor, "USA_XEX_SHA256",
                              hashlib.sha256(b"authenticated build-only USA XEX fixture").hexdigest()), \
                 patch.object(extractor, "USA_INDEX_SHA256", hashlib.sha256(index).hexdigest()):
                count = extractor.extract_game_data(archive, output, digest)
            self.assertEqual(count, 2)
            self.assertEqual((output / "DATA" / "INDEX.IND").read_bytes(), index)
            self.assertEqual((output / "DATA" / "MAIN.ARC").read_bytes(), game)
            self.assertFalse((output / "DATA" / "OTHER.ARC").exists())

    def test_rejects_multiple_roots_with_the_same_authenticated_usa_index(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            index_fixture = b"pinned USA INDEX fixture"
            archive, _, index, _ = self._source_zip(
                root,
                extra_members={
                    "assets/DATA/INDEX.IND": index_fixture,
                    "assets/DATA/MAIN.ARC": b"second candidate root",
                },
            )
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            output = root / "out"
            with patch.object(extractor, "USA_XEX_SHA256",
                              hashlib.sha256(b"authenticated build-only USA XEX fixture").hexdigest()), \
                 patch.object(extractor, "USA_INDEX_SHA256", hashlib.sha256(index).hexdigest()):
                with self.assertRaisesRegex(ValueError, "exactly one portable root"):
                    extractor.extract_game_data(archive, output, digest)
            self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()
