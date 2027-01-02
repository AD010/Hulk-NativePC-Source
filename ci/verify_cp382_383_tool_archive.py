#!/usr/bin/env python3
"""Verify and extract the immutable private CP382/CP383 tool bundle."""
from __future__ import annotations

import hashlib
import json
from pathlib import Path
import sys
import zipfile

EXPECTED_ARCHIVE_SHA256 = "633cc157102442a581b0eec3e84214b7e87a2583c86d6f05aadbdfeb6f6e5b8f"
EXPECTED_REVISION = "d9c2c2ef3b5fd5b0592afb466fdfb233dbfe0225"
EXPECTED_FILES = {
    "hulk_pe_file_image.py",
    "audit_usa_owner_registry_pe_file_image_382.py",
    "test_usa_owner_registry_pe_reaudit_382.py",
    "audit_usa_owner_registry_ppc32be_disassembly_383.py",
    "test_usa_owner_registry_ppc32be_disassembly_383.py",
}
EXPECTED_FORMAT = "hulk-cp382-cp383-tools-v1"


class BundleError(ValueError):
    """The pinned private evidence bundle is malformed or has changed."""


def verify_archive(
    archive_path: Path,
    output_dir: Path,
    expected_archive_sha256: str = EXPECTED_ARCHIVE_SHA256,
) -> dict:
    archive_path = archive_path.expanduser().resolve()
    output_dir = output_dir.expanduser().resolve()
    if archive_path == output_dir or archive_path in output_dir.parents:
        raise BundleError("archive and extraction directory must be separate")
    raw = archive_path.read_bytes()
    actual_sha256 = hashlib.sha256(raw).hexdigest()
    if actual_sha256 != expected_archive_sha256:
        raise BundleError(f"archive SHA-256 mismatch: {actual_sha256}")

    try:
        with zipfile.ZipFile(archive_path) as bundle:
            names = bundle.namelist()
            if len(names) != len(set(names)):
                raise BundleError("CP382/383 bundle contains duplicate member names")
            if set(names) != EXPECTED_FILES | {"manifest.json"}:
                raise BundleError(f"unexpected bundle members: {sorted(names)}")
            bad_member = bundle.testzip()
            if bad_member is not None:
                raise BundleError(f"bundle CRC check failed: {bad_member}")
            try:
                manifest = json.loads(bundle.read("manifest.json"))
            except (UnicodeDecodeError, json.JSONDecodeError) as exc:
                raise BundleError("bundle manifest is not valid UTF-8 JSON") from exc
            if manifest.get("format") != EXPECTED_FORMAT:
                raise BundleError("CP382/383 manifest format mismatch")
            if manifest.get("revision") != EXPECTED_REVISION:
                raise BundleError("CP382/383 manifest revision mismatch")

            rows = manifest.get("files")
            if not isinstance(rows, list) or len(rows) != len(EXPECTED_FILES):
                raise BundleError("CP382/383 manifest file count mismatch")
            hashes: dict[str, str] = {}
            for row in rows:
                if not isinstance(row, dict) or set(row) != {"name", "sha256"}:
                    raise BundleError("CP382/383 manifest row schema mismatch")
                name, digest = row["name"], row["sha256"]
                if name in hashes or not isinstance(digest, str) or len(digest) != 64:
                    raise BundleError("CP382/383 manifest has duplicate names or invalid SHA-256")
                try:
                    int(digest, 16)
                except ValueError as exc:
                    raise BundleError("CP382/383 manifest SHA-256 is not hexadecimal") from exc
                hashes[name] = digest.lower()
            if set(hashes) != EXPECTED_FILES:
                raise BundleError("CP382/383 manifest member names mismatch")

            extracted: dict[str, bytes] = {}
            for name in sorted(EXPECTED_FILES):
                data = bundle.read(name)
                if hashlib.sha256(data).hexdigest() != hashes[name]:
                    raise BundleError(f"CP382/383 member SHA-256 mismatch: {name}")
                extracted[name] = data
    except zipfile.BadZipFile as exc:
        raise BundleError("CP382/383 tool archive is not a valid ZIP") from exc

    output_dir.mkdir(parents=True, exist_ok=True)
    for name, data in extracted.items():
        target = (output_dir / name).resolve()
        if output_dir not in target.parents:
            raise BundleError("bundle member escaped extraction directory")
        target.write_bytes(data)
    return manifest


def main(argv: list[str] | None = None) -> int:
    args = sys.argv[1:] if argv is None else argv
    if len(args) != 2:
        print("usage: verify_cp382_383_tool_archive.py ARCHIVE.zip OUTPUT_DIR", file=sys.stderr)
        return 2
    try:
        manifest = verify_archive(Path(args[0]), Path(args[1]))
    except (OSError, BundleError) as exc:
        print(f"CP382/383 tool archive verification failed: {exc}", file=sys.stderr)
        return 1
    print(
        "[CP382/383] verified "
        f"revision={manifest['revision']} members={len(EXPECTED_FILES)} "
        f"archive_sha256={EXPECTED_ARCHIVE_SHA256}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
