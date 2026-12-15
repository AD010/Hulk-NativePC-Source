#!/usr/bin/env python3
"""Extract only authenticated USA game data from a prior owner-private NativePC ZIP."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import shutil
import tempfile
import zipfile

from stage_hulk_private_eor_pack import verify_final_release, valid_game_archive_name

USA_XEX_SHA256 = "346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0"


def verify_source_package_without_runtime_xex(
    archive_path: Path, source_sha: str, source_tree: str, embedded_sync: bool
) -> str | None:
    """Verify the complete old package while removing only the pinned USA XEX.

    The previous transitional package carried default.xex in game/. Its exact
    bytes are authenticated here, then the verifier is run against an identical
    temporary ZIP with that one build-only file removed from both the entries
    and manifest. No other path or fingerprint check is relaxed.
    """
    with zipfile.ZipFile(archive_path) as source:
        xex_entries = [
            info for info in source.infolist()
            if info.filename.startswith("game/")
            and PurePosixPath(info.filename).suffix.casefold() == ".xex"
        ]
        if not xex_entries:
            verify_final_release(
                archive_path, source_sha, source_tree,
                embedded_guest_sync=embedded_sync,
            )
            return None
        if len(xex_entries) != 1 or PurePosixPath(xex_entries[0].filename).name.casefold() != "default.xex":
            raise ValueError("Prior NativePC source ZIP contains an unexpected extra XEX")
        xex_info = xex_entries[0]
        if xex_info.is_dir() or xex_info.file_size == 0:
            raise ValueError("Prior USA XEX source entry is empty or not a regular file")
        xex_digest = hashlib.sha256()
        with source.open(xex_info) as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                xex_digest.update(block)
        actual_xex_sha = xex_digest.hexdigest()
        manifest = json.loads(source.read("build_manifest.json"))
        fingerprints = manifest.get("files_sha256")
        if (actual_xex_sha != USA_XEX_SHA256
                or not isinstance(fingerprints, dict)
                or fingerprints.get(xex_info.filename) != USA_XEX_SHA256):
            raise ValueError("Prior default.xex does not match the pinned USA build-only XEX")

        fingerprints = dict(fingerprints)
        del fingerprints[xex_info.filename]
        manifest = dict(manifest)
        manifest["files_sha256"] = fingerprints
        with tempfile.TemporaryDirectory(prefix="hulk-verified-source-") as temp_dir:
            sanitized = Path(temp_dir) / "source-without-xex.zip"
            with zipfile.ZipFile(sanitized, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as target:
                for info in source.infolist():
                    if info.filename == xex_info.filename:
                        continue
                    if info.filename == "build_manifest.json":
                        target.writestr(
                            info.filename,
                            (json.dumps(manifest, indent=2, sort_keys=True) + "\\n").encode("utf-8"),
                        )
                        continue
                    with source.open(info) as src, target.open(info, "w") as dst:
                        shutil.copyfileobj(src, dst, length=1024 * 1024)
            verify_final_release(
                sanitized, source_sha, source_tree,
                embedded_guest_sync=embedded_sync,
            )
        return xex_info.filename


def extract_game_data(archive_path: Path, output: Path, expected_sha256: str) -> int:
    if len(expected_sha256) != 64 or any(c not in "0123456789abcdefABCDEF" for c in expected_sha256):
        raise ValueError("Expected a complete SHA-256 digest from the private release asset API")
    with archive_path.open("rb") as source:
        digest = hashlib.file_digest(source, "sha256").hexdigest()
    if digest.casefold() != expected_sha256.casefold():
        raise ValueError("Private source game ZIP digest does not match the GitHub release asset")

    with zipfile.ZipFile(archive_path) as archive:
        try:
            manifest = json.loads(archive.read("build_manifest.json"))
        except (KeyError, json.JSONDecodeError) as exc:
            raise ValueError("Private source ZIP has no valid provenance manifest") from exc
        if not isinstance(manifest, dict):
            raise ValueError("Private source ZIP provenance manifest is not an object")
        source_sha = manifest.get("source_commit")
        source_tree = manifest.get("source_tree")
        embedded_sync = manifest.get("embedded_guest_sync", False)
        if not isinstance(source_sha, str) or not isinstance(source_tree, str):
            raise ValueError("Private source ZIP does not identify its source commit/tree")
        # This checks every old runtime, EoR bank, PC UI, USA index and game-file
        # fingerprint before any original data is copied to the new package.
        verified_xex_name = verify_source_package_without_runtime_xex(
            archive_path, source_sha, source_tree, embedded_sync
        )
        members = []
        for info in archive.infolist():
            if not info.filename.startswith("game/"):
                continue
            if info.filename == verified_xex_name:
                # The exact USA source XEX was hash-verified, but it is a
                # build-only input and is deliberately never staged at runtime.
                continue
            if info.is_dir() or not info.file_size:
                raise ValueError("Unsafe or empty entry in the authenticated game directory")
            relative = PurePosixPath(info.filename).relative_to("game")
            if not relative.parts or any(part in ("", ".", "..") for part in relative.parts):
                raise ValueError("Unsafe relative game-data path")
            if relative.suffix.casefold() in {".xex", ".xbe", ".iso", ".xiso"}:
                raise ValueError("Refusing to copy Xbox executable or disc-image files into NativePC assets")
            if not valid_game_archive_name(info.filename):
                raise ValueError("Unsafe, empty or unsupported entry in the authenticated game directory")
            members.append((info, relative))
        if not members:
            raise ValueError("Verified private package has no USA game-data tree")
        if output.exists():
            if not output.is_dir() or any(output.iterdir()):
                raise ValueError("Refusing to overwrite a non-empty NativePC assets directory")
        else:
            output.mkdir(parents=True)
        written = 0
        for info, relative in members:
            target = output.joinpath(*relative.parts)
            target.parent.mkdir(parents=True, exist_ok=True)
            if target.exists() or target.is_symlink():
                raise ValueError("Duplicate or symlink game-data output path")
            with archive.open(info, "r") as src, target.open("xb") as dst:
                shutil.copyfileobj(src, dst, length=1024 * 1024)
            written += 1
        print(f"[HULK/PRIVATE-ASSETS] Extracted {written} authenticated USA game-data files; no XEX/XBE/disc images.")
        return written


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--expected-sha256", required=True)
    args = parser.parse_args()
    extract_game_data(args.archive, args.output, args.expected_sha256)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
