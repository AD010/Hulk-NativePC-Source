#!/usr/bin/env python3
"""Authenticate and privately stage the immutable original USA EoR AOT package."""
from __future__ import annotations

import argparse
import hashlib
import os
from pathlib import Path, PurePosixPath
import shutil
import stat
import sys
import tempfile
import zipfile

ARCHIVE_SHA256 = "95dc6cf2b27443e765e71943d282b9cf31f7b106d2ce0d7648735b29dd8e51c7"
EXPECTED_MEMBERS = {
    "eor_offline/hulk_shader_bank.bin": "994cda2e7027b158de579476657354338a706e0b3fbe61414a2c69b13112ac20",
    "eor_offline/HEORMAT2.bin": "a0ca20fce21a1eb9a5159a40205e0d7f92c970fdf7506a0834432e2d4e20b03d",
    "eor_offline/HEORREF1.bin": "1e41834cbf8047fa69cac92a65db5bc1ba157956905d18041f85a473d0a896a1",
    "eor_offline/HEORSMP1.bin": "59e304eb096793fc26c2af77a1e8f59ea78b8217405e6f0fb533491690cb72c1",
    "eor_offline/HEORVRT1.bin": "82064e54dd6ca98796b08cc92b1f7063321d8e4ca4386bfe861e4569d54f22cd",
    "eor_offline/HEORCND1.bin": "f58d3346f23816d67b40b68e1a770febc96ea85a55be14d35e78e7803bcee123",
}


class PackageError(ValueError):
    pass


def verify_and_extract(archive_path: Path, destination: Path) -> dict[str, str]:
    """Verify archive identity, CRC, exact member set and member digests before staging."""
    archive_path = Path(archive_path)
    destination = Path(destination)
    if not archive_path.is_file() or archive_path.is_symlink():
        raise PackageError("private EoR AOT archive is missing or not a regular file")
    if destination.exists():
        raise PackageError("AOT package destination must not already exist")

    digest = hashlib.sha256()
    with archive_path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    actual_archive_sha = digest.hexdigest()
    if actual_archive_sha != ARCHIVE_SHA256:
        raise PackageError(f"private EoR AOT archive SHA-256 mismatch: {actual_archive_sha}")

    try:
        with zipfile.ZipFile(archive_path, "r") as archive:
            infos = archive.infolist()
            names = [info.filename for info in infos]
            if len(names) != len(set(names)):
                raise PackageError("private EoR AOT archive contains duplicate member names")
            if set(names) != set(EXPECTED_MEMBERS):
                raise PackageError("private EoR AOT archive member set does not match the six pinned files")
            if any(info.is_dir() for info in infos):
                raise PackageError("private EoR AOT archive must contain files only")
            for info in infos:
                path = PurePosixPath(info.filename)
                mode = (info.external_attr >> 16) & 0xFFFF
                if path.is_absolute() or ".." in path.parts or len(path.parts) != 2 or path.parts[0] != "eor_offline":
                    raise PackageError("private EoR AOT archive contains an unsafe member path")
                if stat.S_ISLNK(mode):
                    raise PackageError("private EoR AOT archive contains a symbolic link")
            corrupt = archive.testzip()
            if corrupt is not None:
                raise PackageError(f"private EoR AOT archive CRC failure: {corrupt}")

            verified: dict[str, bytes] = {}
            hashes: dict[str, str] = {}
            for name, expected_sha in EXPECTED_MEMBERS.items():
                data = archive.read(name)
                actual_sha = hashlib.sha256(data).hexdigest()
                if actual_sha != expected_sha:
                    raise PackageError(f"private EoR AOT member SHA-256 mismatch: {name} ({actual_sha})")
                verified[name] = data
                hashes[name] = actual_sha
    except (OSError, zipfile.BadZipFile, RuntimeError) as error:
        if isinstance(error, PackageError):
            raise
        raise PackageError(f"cannot read private EoR AOT archive: {error}") from error

    destination.parent.mkdir(parents=True, exist_ok=True)
    stage = Path(tempfile.mkdtemp(prefix=".hulk-eor-aot-", dir=destination.parent))
    try:
        output = stage / "eor_offline"
        output.mkdir()
        for name, data in verified.items():
            (stage / name).write_bytes(data)
        # Destination must be absent; rename is atomic on the same filesystem.
        os.replace(stage, destination)
    except Exception:
        shutil.rmtree(stage, ignore_errors=True)
        raise
    return hashes


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    try:
        hashes = verify_and_extract(args.archive, args.destination)
    except (OSError, PackageError) as error:
        print(f"[HULK/AOT-PACKAGE] verification failed: {error}", file=sys.stderr)
        return 1
    print(f"[HULK/AOT-PACKAGE] authenticated {len(hashes)} private USA package files")
    for name, digest in hashes.items():
        print(f"[HULK/AOT-PACKAGE] {name} sha256={digest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
