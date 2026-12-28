#!/usr/bin/env python3
"""Package the current zero-Xbox Win64 host build for PRIVATE validation only.

The native_host workflow intentionally builds host/resource libraries and
regression executables. It does not produce a standalone game executable.
This bundle is therefore not a game release and must never be labelled as one.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import tempfile
import zipfile

MANIFEST = "HULK-NATIVEPC-HOST-VALIDATION.json"
ALLOWED_SUFFIXES = {".exe", ".lib"}
FORBIDDEN_SUFFIXES = {".xex", ".xbe", ".iso", ".xiso", ".arc", ".ind", ".dll"}
FORBIDDEN_NAMES = {"incredible_hulk.exe", "default.xex"}


def valid_sha(value: str) -> bool:
    return re.fullmatch(r"[0-9a-f]{40}", value or "") is not None


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def validate_member(name: str) -> None:
    path = PurePosixPath(name)
    if (
        not name
        or path.is_absolute()
        or any(part in ("", ".", "..") for part in path.parts)
        or "\\" in name
        or ":" in name
    ):
        raise ValueError("Unsafe host-validation package path: " + name)
    if path.name.casefold() in FORBIDDEN_NAMES:
        raise ValueError("Host-validation bundle must not contain a game executable or XEX input")
    if path.suffix.casefold() in FORBIDDEN_SUFFIXES:
        raise ValueError("Host-validation bundle contains a forbidden runtime asset: " + name)
    if path.suffix.casefold() not in ALLOWED_SUFFIXES and path.name != MANIFEST:
        raise ValueError("Host-validation bundle contains an unapproved file type: " + name)


def collect_build_files(root: Path, prefix: str) -> dict[str, Path]:
    if root.is_symlink() or not root.is_dir():
        raise ValueError(f"Build root is missing or is a symlink: {prefix}")
    result: dict[str, Path] = {}
    for path in sorted(root.rglob("*")):
        if path.is_symlink():
            raise ValueError(f"Symlink found in build output: {prefix}/{path.relative_to(root).as_posix()}")
        if not path.is_file() or path.suffix.casefold() not in ALLOWED_SUFFIXES:
            continue
        name = f"{prefix}/{path.relative_to(root).as_posix()}"
        validate_member(name)
        if path.stat().st_size <= 0:
            raise ValueError("Empty build output: " + name)
        result[name] = path
    return result


def collect_files(native_root: Path, resource_root: Path) -> dict[str, Path]:
    files = collect_build_files(native_root, "native_build")
    resource_files = collect_build_files(resource_root, "resource_build")
    if not any(name.startswith("native_build/") and name.endswith(".lib") for name in files):
        raise ValueError("NativePC build produced no host or GPU static libraries")
    if not any(name.startswith("native_build/") and name.endswith(".exe") for name in files):
        raise ValueError("NativePC build produced no C++ regression executables")
    if not any(
        name.startswith("resource_build/") and Path(name).name.startswith("hulk_export_native_")
        and name.endswith(".exe")
        for name in resource_files
    ):
        raise ValueError("NativePC offline model/texture converter executables are missing")
    files.update(resource_files)
    if not files:
        raise ValueError("No host-validation build outputs were found")
    return dict(sorted(files.items()))


def verify_archive(path: Path, revision: str, source_tree: str) -> list[str]:
    if not valid_sha(revision) or not valid_sha(source_tree):
        raise ValueError("Invalid source provenance SHA")
    with zipfile.ZipFile(path) as archive:
        entries = archive.infolist()
        names = [entry.filename for entry in entries]
        folded = [name.casefold() for name in names]
        if len(folded) != len(set(folded)):
            raise ValueError("Duplicate case-insensitive host-validation package member")
        if any(entry.is_dir() or entry.file_size <= 0 for entry in entries):
            raise ValueError("Host-validation package contains an empty entry")
        if archive.testzip() is not None:
            raise ValueError("Host-validation ZIP CRC verification failed")
        if MANIFEST not in names:
            raise ValueError("Host-validation manifest is missing")
        manifest = json.loads(archive.read(MANIFEST))
        expected = {
            "schema": 1,
            "format": "hulk_nativepc_host_validation",
            "source_commit": revision,
            "source_tree": source_tree,
            "runtime_status": "host_validation_only",
            "game_executable": False,
            "gameplay_certified": False,
            "zero_xbox_host": True,
        }
        if not isinstance(manifest, dict) or any(manifest.get(key) != value for key, value in expected.items()):
            raise ValueError("Host-validation provenance/status mismatch")
        records = manifest.get("files")
        if not isinstance(records, list) or not records:
            raise ValueError("Host-validation file inventory is missing")
        expected_names = {record.get("path") for record in records if isinstance(record, dict)}
        if len(expected_names) != len(records) or set(names) != expected_names | {MANIFEST}:
            raise ValueError("Host-validation ZIP inventory differs from its manifest")
        native_lib = False
        native_test = False
        resource_tool = False
        for record in records:
            name = record["path"]
            validate_member(name)
            payload = archive.read(name)
            if len(payload) != record.get("size") or sha256_bytes(payload) != record.get("sha256"):
                raise ValueError("Host-validation member hash/size mismatch: " + name)
            native_lib |= name.startswith("native_build/") and name.endswith(".lib")
            native_test |= name.startswith("native_build/") and name.endswith(".exe")
            resource_tool |= (
                name.startswith("resource_build/")
                and Path(name).name.startswith("hulk_export_native_")
                and name.endswith(".exe")
            )
        if not (native_lib and native_test and resource_tool):
            raise ValueError("Host-validation bundle is missing a required build-output class")
    return sorted(names)


def package(
    native_root: Path,
    resource_root: Path,
    output: Path,
    revision: str,
    source_tree: str,
) -> None:
    if not valid_sha(revision) or not valid_sha(source_tree):
        raise ValueError("Invalid source provenance SHA")
    files = collect_files(native_root, resource_root)
    records = [
        {"path": name, "size": path.stat().st_size, "sha256": sha256_file(path)}
        for name, path in files.items()
    ]
    manifest = {
        "schema": 1,
        "format": "hulk_nativepc_host_validation",
        "source_commit": revision,
        "source_tree": source_tree,
        "runtime_status": "host_validation_only",
        "game_executable": False,
        "gameplay_certified": False,
        "zero_xbox_host": True,
        "notes": [
            "This archive contains Win64 Vulkan host/resource build outputs and regression executables only.",
            "It is not a playable game package and does not contain incredible_hulk.exe.",
            "Original game archives, XEX/XBE files, and transitional guest runtimes are not included.",
        ],
        "files": records,
    }
    output.parent.mkdir(parents=True, exist_ok=True)
    temporary = output.with_suffix(output.suffix + ".tmp")
    try:
        with zipfile.ZipFile(
            temporary, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=5
        ) as archive:
            for name, source in files.items():
                archive.write(source, name)
            archive.writestr(MANIFEST, json.dumps(manifest, indent=2, sort_keys=True) + "\n")
        verify_archive(temporary, revision, source_tree)
        temporary.replace(output)
    finally:
        temporary.unlink(missing_ok=True)
    print(
        f"[HULK/NATIVEPC-PRIVATE-BUNDLE] {len(records)} build outputs; "
        f"{output.stat().st_size} bytes; HOST VALIDATION ONLY"
    )


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--native-build", type=Path, required=True)
    parser.add_argument("--resource-build", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--revision", required=True)
    parser.add_argument("--source-tree", required=True)
    parser.add_argument("--verify-archive", action="store_true")
    args = parser.parse_args()
    if args.verify_archive:
        files = verify_archive(args.output, args.revision, args.source_tree)
        print(f"[HULK/NATIVEPC-PRIVATE-BUNDLE] verified {len(files) - 1} members; HOST VALIDATION ONLY")
    else:
        package(
            args.native_build,
            args.resource_build,
            args.output,
            args.revision,
            args.source_tree,
        )


if __name__ == "__main__":
    main()
