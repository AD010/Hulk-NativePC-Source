#!/usr/bin/env python3
"""Synthetic security and determinism regressions for CP382/CP383 evidence helpers."""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "ci"))

import package_cp382_383_audit as package
import verify_cp382_383_tool_archive as verify


def valid_cp382():
    return {
        "status": "CORRECTED_SOURCE_WINDOWS_ONLY",
        "source": {
            "pe_file_image_sha256": package.PE_FILE_IMAGE_SHA256,
            "source_layout": "decrypted_pe_file_image_pointer_to_raw_data",
            "text": {"rva": "0x1B2000", "raw_pointer": "0x1A6600"},
            "pdata": {"function_count": 31053},
        },
        "counts": {"source_leads": 31},
        "candidates": [
            {"semantic_status": "UNASSIGNED_REVALIDATION_CANDIDATE"}
            for _ in range(31)
        ],
    }


def valid_cp383():
    return {
        "status": "STATIC_DISASSEMBLY_ONLY",
        "source": {
            "pe_file_image_sha256": package.PE_FILE_IMAGE_SHA256,
            "source_layout": "decrypted_pe_file_image_pointer_to_raw_data",
            "text": {"rva": "0x1B2000", "raw_pointer": "0x1A6600"},
            "pdata": {"function_count": 31053},
        },
        "decoder": {"version": "5.0.9"},
        "counts": {
            "source_candidate_leads": 31,
            "disassembled_instructions": 128,
        },
        "windows": [
            {"semantic_status": "UNASSIGNED_STATIC_DISASSEMBLY_ONLY"}
        ],
    }


class VerifyToolArchiveTests(unittest.TestCase):
    def make_archive(self, root: Path, *, wrong_member_hash=False) -> tuple[Path, dict[str, bytes]]:
        archive_path = root / "tools.zip"
        members = {
            name: ("synthetic:" + name).encode("utf-8")
            for name in sorted(verify.EXPECTED_FILES)
        }
        rows = [
            {
                "name": name,
                "sha256": (
                    "0" * 64 if wrong_member_hash
                    else hashlib.sha256(data).hexdigest()
                ),
            }
            for name, data in members.items()
        ]
        manifest = {
            "format": verify.EXPECTED_FORMAT,
            "revision": verify.EXPECTED_REVISION,
            "files": rows,
        }
        with zipfile.ZipFile(archive_path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            for name, data in members.items():
                archive.writestr(name, data)
            archive.writestr(
                "manifest.json",
                json.dumps(manifest, sort_keys=True).encode("utf-8"),
            )
        return archive_path, members

    def test_extracts_only_pinned_members_after_hash_and_crc_validation(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive_path, members = self.make_archive(root)
            digest = hashlib.sha256(archive_path.read_bytes()).hexdigest()
            output = root / "out"
            manifest = verify.verify_archive(archive_path, output, digest)
            self.assertEqual(manifest["revision"], verify.EXPECTED_REVISION)
            self.assertEqual({p.name for p in output.iterdir()}, verify.EXPECTED_FILES)
            for name, data in members.items():
                self.assertEqual((output / name).read_bytes(), data)

    def test_rejects_archive_hash_mismatch_before_extraction(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive_path, _ = self.make_archive(root)
            with self.assertRaisesRegex(verify.BundleError, "archive SHA-256 mismatch"):
                verify.verify_archive(archive_path, root / "out", "0" * 64)
            self.assertFalse((root / "out").exists())

    def test_rejects_member_hash_mismatch(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive_path, _ = self.make_archive(root, wrong_member_hash=True)
            digest = hashlib.sha256(archive_path.read_bytes()).hexdigest()
            with self.assertRaisesRegex(verify.BundleError, "member SHA-256 mismatch"):
                verify.verify_archive(archive_path, root / "out", digest)
            self.assertFalse((root / "out").exists())


class PackageAuditTests(unittest.TestCase):
    def write_reports(self, root: Path):
        cp382 = root / "cp382.json"
        cp383 = root / "cp383.json"
        cp382.write_text(json.dumps(valid_cp382(), sort_keys=True), encoding="utf-8")
        cp383.write_text(json.dumps(valid_cp383(), sort_keys=True), encoding="utf-8")
        return cp382, cp383

    def package(self, root: Path) -> tuple[Path, str]:
        cp382, cp383 = self.write_reports(root)
        output = root / "reports.zip"
        digest = package.package_reports(
            cp382, cp383, output,
            "0123456789abcdef0123456789abcdef01234567",
            "53270000000",
            package.TOOL_ARCHIVE_SHA256,
        )
        return output, digest

    def test_packages_only_two_static_reports_and_sha_manifest(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output, digest = self.package(root)
            self.assertEqual(hashlib.sha256(output.read_bytes()).hexdigest(), digest)
            with zipfile.ZipFile(output) as archive:
                self.assertIsNone(archive.testzip())
                self.assertEqual(
                    set(archive.namelist()),
                    set(package.REPORT_NAMES) | {"manifest.json"},
                )
                manifest = json.loads(archive.read("manifest.json"))
                self.assertEqual(manifest["pe_file_image_sha256"], package.PE_FILE_IMAGE_SHA256)
                self.assertEqual(manifest["tool_archive_sha256"], package.TOOL_ARCHIVE_SHA256)
                for row in manifest["reports"]:
                    self.assertEqual(
                        hashlib.sha256(archive.read(row["name"])).hexdigest(),
                        row["sha256"],
                    )
                self.assertNotIn("default.xex", archive.namelist())

    def test_rejects_assigned_cp382_semantic_role(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            cp382, cp383 = self.write_reports(root)
            data = valid_cp382()
            data["candidates"][0]["semantic_status"] = "OWNER_TABLE_INSERT"
            cp382.write_text(json.dumps(data), encoding="utf-8")
            with self.assertRaisesRegex(package.ReportError, "semantic assignments"):
                package.package_reports(
                    cp382, cp383, root / "bad.zip",
                    "0123456789abcdef0123456789abcdef01234567",
                    "53270000000", package.TOOL_ARCHIVE_SHA256,
                )

    def test_rejects_assigned_cp383_semantic_role(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            cp382, cp383 = self.write_reports(root)
            data = valid_cp383()
            data["windows"][0]["semantic_status"] = "VM_POOL_ALLOCATE"
            cp383.write_text(json.dumps(data), encoding="utf-8")
            with self.assertRaisesRegex(package.ReportError, "semantic assignments"):
                package.package_reports(
                    cp382, cp383, root / "bad.zip",
                    "0123456789abcdef0123456789abcdef01234567",
                    "53270000000", package.TOOL_ARCHIVE_SHA256,
                )

    def test_rejects_source_identity_or_tools_hash_drift(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            cp382, cp383 = self.write_reports(root)
            data = valid_cp383()
            data["source"]["pe_file_image_sha256"] = "0" * 64
            cp383.write_text(json.dumps(data), encoding="utf-8")
            with self.assertRaisesRegex(package.ReportError, "PE file-image identity"):
                package.package_reports(
                    cp382, cp383, root / "bad.zip",
                    "0123456789abcdef0123456789abcdef01234567",
                    "53270000000", package.TOOL_ARCHIVE_SHA256,
                )
            cp382, cp383 = self.write_reports(root)
            with self.assertRaisesRegex(package.ReportError, "archive SHA-256 mismatch"):
                package.package_reports(
                    cp382, cp383, root / "bad.zip",
                    "0123456789abcdef0123456789abcdef01234567",
                    "53270000000", "0" * 64,
                )


if __name__ == "__main__":
    unittest.main(verbosity=2)
