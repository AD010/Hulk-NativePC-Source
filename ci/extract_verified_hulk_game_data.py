#!/usr/bin/env python3
"""Extract only authenticated USA game data from a prior owner-private NativePC ZIP."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import shutil
import tempfile
import zipfile

from stage_hulk_private_eor_pack import verify_final_release, valid_portable_game_data_name

USA_XEX_SHA256 = "346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0"
USA_INDEX_SHA256 = "ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d"


def portable_data_root(name: str) -> str | None:
    """Return the first path component for canonical or historical game-data roots."""
    if not isinstance(name, str) or "/" not in name:
        return None
    root = name.split("/", 1)[0]
    return root if root.casefold() in {"data", "game", "assets"} else None


def verify_source_package_without_runtime_xex(
    archive_path: Path, source_sha: str, source_tree: str, embedded_sync: bool
) -> str | None:
    """Verify the complete old package while removing only the pinned USA XEX.

    Previous private packages carried build-only default.xex under either
    game/ or the earlier assets/ root. Its exact bytes are authenticated here,
    then the verifier is run against an identical
    temporary ZIP with that one build-only file removed from both the entries
    and manifest. No other path or fingerprint check is relaxed.
    """
    with zipfile.ZipFile(archive_path) as source:
        xex_entries = [
            info for info in source.infolist()
            if portable_data_root(info.filename) is not None
            and PurePosixPath(info.filename).suffix.casefold() == ".xex"
        ]
        if not xex_entries:
            verify_final_release(
                archive_path, source_sha, source_tree,
                embedded_guest_sync=embedded_sync, allow_legacy_runtime=True,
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
                            (json.dumps(manifest, indent=2, sort_keys=True)).encode("utf-8"),
                        )
                        continue
                    with source.open(info) as src, target.open(info, "w") as dst:
                        shutil.copyfileobj(src, dst, length=1024 * 1024)
            verify_final_release(
                sanitized, source_sha, source_tree,
                embedded_guest_sync=embedded_sync, allow_legacy_runtime=True,
            )
        return xex_info.filename


def _extract_direct_runtime_assets(archive: zipfile.ZipFile, output: Path) -> int:
    try:
        manifest = json.loads(archive.read("NATIVEPC-MANIFEST.json"))
    except (KeyError, json.JSONDecodeError) as exc:
        raise ValueError("Direct NativePC ZIP has no valid provenance manifest") from exc
    source_sha, source_tree = manifest.get("source_commit"), manifest.get("source_tree")
    if (not isinstance(source_sha, str) or not isinstance(source_tree, str)
            or len(source_sha) != 40 or len(source_tree) != 40
            or any(c not in "0123456789abcdef" for c in source_sha + source_tree)
            or manifest.get("gameplay_certified") is not False
            or manifest.get("runtime_status") != "single_executable_static_xexrecomp_eor_vulkan_candidate"):
        raise ValueError("Direct NativePC ZIP provenance or runtime status is invalid")
    fingerprints = manifest.get("sha256")
    entries = archive.infolist()
    names = [info.filename for info in entries]
    if (not isinstance(fingerprints, dict)
            or set(names) != set(fingerprints) | {"NATIVEPC-MANIFEST.json"}
            or len(names) != len({name.casefold() for name in names})
            or archive.testzip() is not None):
        raise ValueError("Direct NativePC ZIP inventory or CRC is invalid")
    if not {"incredible_hulk.exe", "incredible_hulk.toml"}.issubset(names):
        raise ValueError("Direct NativePC ZIP is missing its product executable or configuration")
    if any(name in {"HulkXexNative.exe", "HulkXexNative.dll", "HulkXexNative_code.dll",
                    "HulkXexNative.lib", "rexruntime.dll", "rexgpu-xenos.dll"} for name in names):
        raise ValueError("Direct NativePC ZIP contains a forbidden runtime dependency")
    assets, index_verified = [], False
    for info in entries:
        name = info.filename
        if info.is_dir() or info.file_size == 0:
            raise ValueError("Direct NativePC ZIP contains an empty or directory entry")
        if name == "NATIVEPC-MANIFEST.json":
            continue
        digest = hashlib.sha256(archive.read(info)).hexdigest()
        if fingerprints.get(name) != digest:
            raise ValueError("Direct NativePC ZIP fingerprint mismatch: " + name)
        root_name = portable_data_root(name)
        if root_name is None:
            continue
        relative_text = name.split("/", 1)[1]
        if not relative_text or not valid_portable_game_data_name(name):
            raise ValueError("Unsafe or forbidden USA Data path in direct NativePC ZIP")
        relative = PurePosixPath(relative_text)
        if relative.suffix.casefold() in {".xex", ".xbe", ".iso", ".xiso"}:
            raise ValueError("Direct NativePC ZIP includes an Xbox executable or disc image")
        if relative.name.casefold() == "index.ind" and digest == USA_INDEX_SHA256:
            index_verified = True
        assets.append((info, relative))
    if (not assets or len(assets) != manifest.get("assets_files")
            or manifest.get("usa_index_sha256") != USA_INDEX_SHA256 or not index_verified):
        raise ValueError("Direct NativePC ZIP does not contain an authenticated USA data tree")
    if output.exists():
        if not output.is_dir() or any(output.iterdir()):
            raise ValueError("Refusing to overwrite a non-empty NativePC Data staging directory")
    else:
        output.mkdir(parents=True)
    for info, relative in assets:
        target = output.joinpath(*relative.parts)
        target.parent.mkdir(parents=True, exist_ok=True)
        if target.exists() or target.is_symlink():
            raise ValueError("Duplicate or symlink game-data output path")
        with archive.open(info, "r") as src, target.open("xb") as dst:
            shutil.copyfileobj(src, dst, length=1024 * 1024)
    print(f"[HULK/PRIVATE-ASSETS] Extracted {len(assets)} fingerprint-verified USA game-data files from direct NativePC ZIP.")
    return len(assets)


def extract_game_data(archive_path: Path, output: Path, expected_sha256: str) -> int:
    if len(expected_sha256) != 64 or any(c not in "0123456789abcdefABCDEF" for c in expected_sha256):
        raise ValueError("Expected a complete SHA-256 digest from the private release asset API")
    with archive_path.open("rb") as source:
        digest = hashlib.file_digest(source, "sha256").hexdigest()
    if digest.casefold() != expected_sha256.casefold():
        raise ValueError("Private source game ZIP digest does not match the GitHub release asset")
    with zipfile.ZipFile(archive_path) as archive:
        if "NATIVEPC-MANIFEST.json" in archive.namelist():
            return _extract_direct_runtime_assets(archive, output)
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
        verified_xex_name = verify_source_package_without_runtime_xex(
            archive_path, source_sha, source_tree, embedded_sync
        )
        members = []
        for info in archive.infolist():
            root_name = portable_data_root(info.filename)
            if root_name is None or info.filename == verified_xex_name:
                continue
            if info.is_dir() or not info.file_size:
                raise ValueError("Unsafe or empty entry in the authenticated Data directory")
            relative = PurePosixPath(info.filename).relative_to(root_name)
            if not relative.parts or any(part in ("", ".", "..") for part in relative.parts):
                raise ValueError("Unsafe relative game-data path")
            if relative.suffix.casefold() in {".xex", ".xbe", ".iso", ".xiso"}:
                raise ValueError("Refusing to copy Xbox executable or disc-image files into Windows Data")
            if not valid_portable_game_data_name(info.filename):
                raise ValueError("Unsafe, empty or unsupported entry in the authenticated Data directory")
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
        print(f"[HULK/PRIVATE-ASSETS] Extracted {written} authenticated USA Data files; no XEX/XBE/disc images.")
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
