import hashlib
import json
from pathlib import Path
import tempfile
import unittest
import zipfile
from unittest.mock import patch

import extract_verified_hulk_game_data as extractor


class ExtractVerifiedGameDataTests(unittest.TestCase):
    def test_extracts_only_the_verified_game_tree(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive = root / "private-game.zip"
            output = root / "assets"
            index = b"pinned USA INDEX fixture"
            manifest = {
                "source_commit": "a" * 40,
                "source_tree": "b" * 40,
                "embedded_guest_sync": False,
            }
            with zipfile.ZipFile(archive, "w") as z:
                z.writestr("build_manifest.json", json.dumps(manifest))
                z.writestr("game/DATA/INDEX.IND", index)
                z.writestr("game/DATA/MAIN.ARC", b"game archive")
                z.writestr("incredible_hulk.exe", b"old exe must not be extracted")
                z.writestr("rexruntime.dll", b"old runtime must not be extracted")
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            with patch.object(extractor, "verify_final_release") as verify:
                count = extractor.extract_game_data(archive, output, digest)
            verify.assert_called_once_with(
                archive, "a" * 40, "b" * 40, embedded_guest_sync=False
            )
            self.assertEqual(count, 2)
            self.assertEqual((output / "DATA" / "INDEX.IND").read_bytes(), index)
            self.assertEqual((output / "DATA" / "MAIN.ARC").read_bytes(), b"game archive")
            self.assertFalse((output / "incredible_hulk.exe").exists())
            self.assertFalse((output / "rexruntime.dll").exists())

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

    def test_rejects_xex_in_game_tree(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            archive = root / "private-game.zip"
            manifest = {"source_commit": "a" * 40, "source_tree": "b" * 40}
            with zipfile.ZipFile(archive, "w") as z:
                z.writestr("build_manifest.json", json.dumps(manifest))
                z.writestr("game/DATA/default.xex", b"forbidden")
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            with patch.object(extractor, "verify_final_release"):
                with self.assertRaisesRegex(ValueError, "Xbox executable"):
                    extractor.extract_game_data(archive, root / "assets", digest)


if __name__ == "__main__":
    unittest.main()
