#!/usr/bin/env python3
"""Extract only authenticated USA game data from a prior owner-private NativePC ZIP."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import shutil
import zipfile

from stage_hulk_private_eor_pack import USA_INDEX_ARCHIVE_PATHS, valid_portable_game_data_name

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
    """Authenticate only the USA data tree needed for recovery.

    Old runtime executables/configurations are irrelevant to data recovery and
    can legitimately predate current runtime acceptance rules. The archive
    itself is authenticated by the private release asset SHA-256; every
    extracted game-data member is independently checked against its embedded
    build manifest and the pinned USA INDEX. No runtime file is extracted.
    """
    if (not isinstance(source_sha, str) or len(source_sha) != 40
            or any(c not in "0123456789abcdef" for c in source_sha)
            or not isinstance(source_tree, str) or len(source_tree) != 40
            or any(c not in "0123456789abcdef" for c in source_tree)
            or type(embedded_sync) is not bool):
        raise ValueError("Invalid prior NativePC source provenance")
    with zipfile.ZipFile(archive_path) as source:
        names = [info.filename for info in source.infolist()]
        if len(names) != len({name.casefold() for name in names}):
            raise ValueError("Prior NativePC source ZIP has duplicate case-insensitive paths")
        try:
            manifest = json.loads(source.read("build_manifest.json"))
        except (KeyError, json.JSONDecodeError) as exc:
            raise ValueError("Private source ZIP has no valid provenance manifest") from exc
        if (not isinstance(manifest, dict)
                or manifest.get("source_commit") != source_sha
                or manifest.get("source_tree") != source_tree
                or manifest.get("embedded_guest_sync", False) is not embedded_sync):
            raise ValueError("Prior NativePC source ZIP provenance mismatch")
        fingerprints = manifest.get("files_sha256")
        if not isinstance(fingerprints, dict):
            raise ValueError("Prior NativePC source ZIP has no file fingerprint inventory")

        data_infos = []
        roots = set()
        xex_infos = []
        for info in source.infolist():
            root = portable_data_root(info.filename)
            if root is None:
                continue
            if info.is_dir() or info.file_size <= 0:
                raise ValueError("Unsafe or empty entry in authenticated USA data tree")
            relative = PurePosixPath(info.filename).relative_to(root)
            if not relative.parts or any(part in ("", ".", "..") for part in relative.parts):
                raise ValueError("Unsafe relative USA game-data path")
            suffix = relative.suffix.casefold()
            if suffix in {".xbe", ".iso", ".xiso"}:
                raise ValueError("Prior NativePC source ZIP contains an unexpected Xbox image")
            if suffix == ".xex":
                if relative.name.casefold() != "default.xex":
                    raise ValueError("Prior NativePC source ZIP contains an unexpected extra XEX")
                xex_infos.append((info, root))
            else:
                if not valid_portable_game_data_name(info.filename):
                    raise ValueError("Unsafe or forbidden USA game-data path")
                roots.add(root.casefold())
                data_infos.append((info, root, relative))

        if not roots:
            # Report only sanitized top-level prefixes and the final path
            # components of INDEX.IND candidates. This is enough to diagnose
            # historical ZIP layouts without dumping proprietary file lists.
            prefix_counts = {}
            index_suffixes = []
            for name in fingerprints:
                if not isinstance(name, str):
                    continue
                normalized = name.replace(chr(92), "/").strip("/")
                parts = [part for part in normalized.split("/") if part]
                if len(parts) > 1:
                    prefix_counts[parts[0]] = prefix_counts.get(parts[0], 0) + 1
                if parts and parts[-1].casefold() == "index.ind":
                    index_suffixes.append("/".join(parts[-3:]))
            prefix_summary = ", ".join(
                f"{prefix}={count}" for prefix, count in
                sorted(prefix_counts.items(), key=lambda item: item[0].casefold())[:24]
            ) or "<no nested manifest paths>"
            index_summary = ", ".join(sorted(set(index_suffixes))[:8]) or "<none>"
            raise ValueError(
                "Prior NativePC source ZIP has no portable USA game-data root; "
                f"manifest prefixes: {prefix_summary}; INDEX.IND paths: {index_summary}"
            )
        if len(xex_infos) > 1:
            raise ValueError("Prior NativePC source ZIP contains multiple default.xex entries")

        actual_data_names = {info.filename for info, _, _ in data_infos}
        manifest_data_names = {
            name for name in fingerprints
            if isinstance(name, str) and portable_data_root(name) is not None
            and PurePosixPath(name).suffix.casefold() != ".xex"
        }
        if actual_data_names != manifest_data_names:
            raise ValueError("Prior NativePC data tree and manifest inventory differ")

        # A legacy package can contain several independently fingerprinted
        # portable roots (for example, an old assets/ tree beside game/).
        # Authenticate every listed data file, then select only the one root
        # that contains the pinned USA INDEX. Never merge roots together.
        usa_index_roots = set()
        for info, root, relative in data_infos:
            digest = hashlib.sha256()
            with source.open(info) as stream:
                for block in iter(lambda: stream.read(1024 * 1024), b""):
                    digest.update(block)
            actual = digest.hexdigest()
            if fingerprints.get(info.filename) != actual:
                raise ValueError("Prior USA data fingerprint mismatch: " + info.filename)
            canonical = "game/" + relative.as_posix()
            if (canonical.casefold() in USA_INDEX_ARCHIVE_PATHS
                    and actual == USA_INDEX_SHA256):
                usa_index_roots.add(root.casefold())
        if len(usa_index_roots) != 1:
            raise ValueError(
                "Prior source ZIP must contain exactly one portable root with the authenticated pinned USA INDEX.IND"
            )
        selected_data_root = next(iter(usa_index_roots))

        verified_xex_name = None
        if xex_infos:
            info, _ = xex_infos[0]
            digest = hashlib.sha256()
            with source.open(info) as stream:
                for block in iter(lambda: stream.read(1024 * 1024), b""):
                    digest.update(block)
            actual_xex_sha = digest.hexdigest()
            if (actual_xex_sha != USA_XEX_SHA256
                    or fingerprints.get(info.filename) != USA_XEX_SHA256):
                raise ValueError("Prior default.xex does not match the pinned USA build-only XEX")
            verified_xex_name = info.filename
        return verified_xex_name, selected_data_root


def _extract_direct_runtime_assets(archive: zipfile.ZipFile, output: Path) -> int:
    """Recover authenticated USA game data without requiring an old runtime to be current.

    The containing private release asset is SHA-256 authenticated by GitHub.
    Its embedded manifest identifies the source revision and records the hash
    of every ZIP member. For recovery, validate every game-data member and the
    pinned USA INDEX independently, but do not gate data recovery on the old
    executable, renderer status, config format, or retired runtime DLLs.
    """
    manifest_name = "NATIVEPC-MANIFEST.json"
    try:
        manifest = json.loads(archive.read(manifest_name))
    except (KeyError, json.JSONDecodeError) as exc:
        raise ValueError("Direct NativePC ZIP has no valid provenance manifest") from exc

    source_sha = manifest.get("source_commit") if isinstance(manifest, dict) else None
    source_tree = manifest.get("source_tree") if isinstance(manifest, dict) else None
    if (not isinstance(source_sha, str) or len(source_sha) != 40
            or any(c not in "0123456789abcdef" for c in source_sha)
            or not isinstance(source_tree, str) or len(source_tree) != 40
            or any(c not in "0123456789abcdef" for c in source_tree)):
        raise ValueError("Direct NativePC ZIP source commit/tree provenance is invalid")

    fingerprints = manifest.get("sha256")
    entries = archive.infolist()
    names = [info.filename for info in entries]
    if (not isinstance(fingerprints, dict)
            or set(names) != set(fingerprints) | {manifest_name}
            or len(names) != len({name.casefold() for name in names})
            or archive.testzip() is not None):
        raise ValueError("Direct NativePC ZIP inventory, duplicate-path, or CRC validation failed")

    assets = []
    roots = set()
    index_verified = False
    for info in entries:
        name = info.filename
        if name == manifest_name:
            continue
        root_name = portable_data_root(name)
        if root_name is None:
            continue

        roots.add(root_name.casefold())
        if info.is_dir() or info.file_size <= 0:
            raise ValueError("Direct NativePC ZIP contains an empty or directory entry in the USA data tree")
        relative_text = name.split("/", 1)[1]
        if not relative_text:
            raise ValueError("Direct NativePC ZIP contains an empty USA data path")
        relative = PurePosixPath(relative_text)
        if (not relative.parts
                or any(part in ("", ".", "..") for part in relative.parts)
                or not valid_portable_game_data_name(name)):
            raise ValueError("Unsafe or forbidden USA Data path in direct NativePC ZIP")
        if relative.suffix.casefold() in {".xex", ".xbe", ".iso", ".xiso"}:
            raise ValueError("Direct NativePC ZIP includes an Xbox executable or disc image in its game-data tree")

        expected_digest = fingerprints.get(name)
        if (not isinstance(expected_digest, str)
                or len(expected_digest) != 64
                or any(c not in "0123456789abcdef" for c in expected_digest)):
            raise ValueError("Direct NativePC ZIP is missing a valid USA data fingerprint: " + name)
        digest = hashlib.sha256()
        with archive.open(info, "r") as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b""):
                digest.update(block)
        actual_digest = digest.hexdigest()
        if expected_digest != actual_digest:
            raise ValueError("Direct NativePC ZIP fingerprint mismatch: " + name)

        canonical_name = "game/" + relative.as_posix()
        if (canonical_name.casefold() in USA_INDEX_ARCHIVE_PATHS
                and actual_digest == USA_INDEX_SHA256):
            index_verified = True
        assets.append((info, relative))

    if len(roots) != 1:
        raise ValueError("Direct NativePC ZIP must contain exactly one USA game-data root")
    expected_count = manifest.get("assets_files")
    if (not assets or type(expected_count) is not int
            or len(assets) != expected_count
            or manifest.get("usa_index_sha256") != USA_INDEX_SHA256
            or not index_verified):
        raise ValueError("Direct NativePC ZIP does not contain the authenticated complete USA data tree")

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

    print(f"[HULK/PRIVATE-ASSETS] Extracted {len(assets)} fingerprint-verified USA game-data files from authenticated NativePC ZIP; prior runtime files ignored.")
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
        verified_xex_name, selected_data_root = verify_source_package_without_runtime_xex(
            archive_path, source_sha, source_tree, embedded_sync
        )
        members = []
        for info in archive.infolist():
            root_name = portable_data_root(info.filename)
            if (root_name is None or info.filename == verified_xex_name
                    or root_name.casefold() != selected_data_root):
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
