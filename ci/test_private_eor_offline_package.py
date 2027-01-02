#!/usr/bin/env python3
"""Synthetic regressions for the authenticated private USA EoR package staging."""
from __future__ import annotations

import hashlib
import sys
import tempfile
from pathlib import Path
import unittest
from unittest import mock
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ci"))
import verify_private_eor_offline_package as package


class OfflinePackageTests(unittest.TestCase):
    def make_archive(self, root: Path, *, extra: bool = False, corrupt_member: bool = False):
        archive_path = root / "fixture.zip"
        payloads = {
            name: ("synthetic:" + name).encode("utf-8")
            for name in package.EXPECTED_MEMBERS
        }
        if corrupt_member:
            first = next(iter(payloads))
            payloads[first] += b":tampered"
        member_hashes = {
            name: hashlib.sha256(data).hexdigest()
            for name, data in payloads.items()
        }
        with zipfile.ZipFile(archive_path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            for name, data in payloads.items():
                archive.writestr(name, data)
            if extra:
                archive.writestr("eor_offline/unexpected.bin", b"extra")
        return archive_path, payloads, member_hashes

    def test_verifies_and_stages_exact_six_members(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive_path, payloads, hashes = self.make_archive(root)
            archive_hash = hashlib.sha256(archive_path.read_bytes()).hexdigest()
            destination = root / "verified"
            with (
                mock.patch.object(package, "ARCHIVE_SHA256", archive_hash),
                mock.patch.object(package, "EXPECTED_MEMBERS", hashes),
            ):
                result = package.verify_and_extract(archive_path, destination)
            self.assertEqual(result, hashes)
            self.assertEqual(
                {p.relative_to(destination).as_posix() for p in destination.rglob("*") if p.is_file()},
                set(hashes),
            )
            for name, data in payloads.items():
                self.assertEqual((destination / name).read_bytes(), data)

    def test_rejects_archive_digest_drift_before_creating_destination(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive_path, _, hashes = self.make_archive(root)
            destination = root / "verified"
            with (
                mock.patch.object(package, "ARCHIVE_SHA256", "0" * 64),
                mock.patch.object(package, "EXPECTED_MEMBERS", hashes),
                self.assertRaisesRegex(package.PackageError, "archive SHA-256 mismatch"),
            ):
                package.verify_and_extract(archive_path, destination)
            self.assertFalse(destination.exists())

    def test_rejects_extra_member_and_member_digest_drift(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive_path, _, hashes = self.make_archive(root, extra=True)
            archive_hash = hashlib.sha256(archive_path.read_bytes()).hexdigest()
            destination = root / "extra"
            with (
                mock.patch.object(package, "ARCHIVE_SHA256", archive_hash),
                mock.patch.object(package, "EXPECTED_MEMBERS", hashes),
                self.assertRaisesRegex(package.PackageError, "member set"),
            ):
                package.verify_and_extract(archive_path, destination)
            self.assertFalse(destination.exists())

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive_path, _, hashes = self.make_archive(root)
            archive_hash = hashlib.sha256(archive_path.read_bytes()).hexdigest()
            wrong = dict(hashes)
            wrong[next(iter(wrong))] = "f" * 64
            destination = root / "wrong-member"
            with (
                mock.patch.object(package, "ARCHIVE_SHA256", archive_hash),
                mock.patch.object(package, "EXPECTED_MEMBERS", wrong),
                self.assertRaisesRegex(package.PackageError, "member SHA-256 mismatch"),
            ):
                package.verify_and_extract(archive_path, destination)
            self.assertFalse(destination.exists())

    def test_refuses_to_overwrite_existing_destination(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive_path, _, hashes = self.make_archive(root)
            archive_hash = hashlib.sha256(archive_path.read_bytes()).hexdigest()
            destination = root / "already-there"
            destination.mkdir()
            (destination / "keep.txt").write_text("keep", encoding="utf-8")
            with (
                mock.patch.object(package, "ARCHIVE_SHA256", archive_hash),
                mock.patch.object(package, "EXPECTED_MEMBERS", hashes),
                self.assertRaisesRegex(package.PackageError, "must not already exist"),
            ):
                package.verify_and_extract(archive_path, destination)
            self.assertEqual((destination / "keep.txt").read_text(encoding="utf-8"), "keep")


if __name__ == "__main__":
    unittest.main(verbosity=2)
