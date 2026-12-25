#!/usr/bin/env python3
"""Stage an already authenticated Advance485 PC ARC generation for Category=11.

This tool performs no asset conversion. It validates the existing 19 ARC +
index.ind generation against manifest485.json and the internal PC index/ARC
catalogs, then copies those bytes unchanged into HulkBridge/Data/.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import mmap
import shutil
import struct
from pathlib import Path

GENERATION = "Advance485"
ARCHIVES = (
    ("Models", "MODELS.ARC"),
    ("ShaderEffects", "SHADEREF.ARC"),
    ("Textures", "TEXTURES.ARC"),
    ("Havoks", "HAVOKS.ARC"),
    ("HavokMopps", "HAVOKMOP.ARC"),
    ("PclEffects", "PCLEFFEC.ARC"),
    ("QuickDatas", "QUICKDAT.ARC"),
    ("Skeletons", "SKELETON.ARC"),
    ("Sounds", "SOUNDS.ARC"),
    ("FmodProjects", "FMODPROJ.ARC"),
    ("WaveBanks", "WAVEBANK.ARC"),
    ("Datasets", "DATASETS.ARC"),
    ("Animations", "ANIMATIO.ARC"),
    ("Objects", "OBJECTS.ARC"),
    ("QDMetadatas", "QDMETADA.ARC"),
    ("Fonts", "FONTS.ARC"),
    ("Binaries", "BINARIES.ARC"),
    ("SurfaceDatas", "SURFACED.ARC"),
    ("ToneMapCurves", "TONEMAPC.ARC"),
)
ARCHIVE_NAMES = tuple(name for _group, name in ARCHIVES)
MAP_HEADER = b"HULKBRIDGE-PC-retail-v1\nindex.ind\n"
ARC_LIMIT = 0x7FFFFFE0
INDEX_LIMIT = 8 << 20
FOOTER_LIMIT = 8 << 20
MAX_GROUP_RECORDS = 100_000


def sha256_file(path: Path) -> str:
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def fail(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def parse_pc_index(data: bytes):
    """Parse the original little-endian 26-group PC IND layout."""
    fail(24 <= len(data) <= INDEX_LIMIT, "Invalid PC index size")
    count = struct.unpack_from("<I", data, 0)[0]
    fail(count == 52, "PC index does not contain the original 26 groups")
    offsets = struct.unpack_from("<53I", data, 4)
    fail(offsets[0] == 216 and offsets[-1] == len(data) - 4,
         "PC index offset table bounds are invalid")
    fail(struct.unpack_from("<I", data, len(data) - 4)[0] == 1000,
         "PC index footer marker is invalid")
    fail(all(a < b for a, b in zip(offsets, offsets[1:])),
         "PC index group offsets are not strictly increasing")
    groups = []
    seen_names = set()
    for i in range(26):
        a, b, c = offsets[2 * i:2 * i + 3]
        end = data.find(b"\0", a, b)
        fail(end > a and end < b, f"Malformed PC index group name #{i}")
        try:
            name = data[a:end].decode("ascii")
        except UnicodeDecodeError as exc:
            raise ValueError(f"Non-ASCII PC index group name #{i}") from exc
        fail(name not in seen_names, f"Duplicate PC index group: {name}")
        seen_names.add(name)
        count_here = struct.unpack_from("<I", data, b)[0]
        fail(c - b == 4 + 16 * count_here,
             f"Invalid PC index property table for {name}")
        ids = struct.unpack_from(f"<{count_here}I", data, b + 4) if count_here else ()
        fail(all(x < y for x, y in zip(ids, ids[1:])),
             f"Unsorted or duplicate resource IDs in {name}")
        props = {}
        prop_at = b + 4 + count_here * 4
        for j, key in enumerate(ids):
            props[key] = struct.unpack_from("<III", data, prop_at + 12 * j)
        groups.append((name, props))
    return groups


def validate_arc(path: Path, rows: dict[int, tuple[int, int, int]]) -> dict:
    """Validate a PC ARC through mmap; large archives are not read into RAM."""
    size = path.stat().st_size
    fail(32 <= size <= ARC_LIMIT, f"ARC size outside Win32 file limit: {path.name}")
    fail(size % 32 == 0, f"ARC is not 32-byte aligned: {path.name}")
    fail(len(rows) <= MAX_GROUP_RECORDS, f"Too many records in {path.name}")
    with path.open("rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as arc:
        directory = struct.unpack_from("<I", arc, 0)[0]
        fail(4 <= directory <= size - 4, f"Invalid ARC directory offset: {path.name}")
        fail(size - directory <= FOOTER_LIMIT, f"ARC footer too large: {path.name}")
        count = struct.unpack_from("<I", arc, directory)[0]
        fail(count == len(rows), f"ARC/index record count mismatch: {path.name}")
        previous_end = 4
        for off, length, reserved in sorted(rows.values()):
            fail(reserved == 0 and length > 0 and off >= previous_end and
                 off <= directory and length <= directory - off,
                 f"Overlapping/out-of-range indexed payload in {path.name}")
            previous_end = off + length
        fail(previous_end == directory,
             f"Indexed payload end differs from ARC directory in {path.name}")
        at = directory + 4
        previous_key = -1
        for key in sorted(rows):
            fail(at + 12 <= size, f"Truncated ARC footer: {path.name}")
            found_key, off, length = struct.unpack_from("<III", arc, at)
            at += 12
            fail(found_key > previous_key and rows[key] == (off, length, 0),
                 f"ARC footer does not match IND for {path.name}/{key:08X}")
            name_end = arc.find(b"\0", at, min(size, at + 241))
            fail(name_end > at and name_end <= at + 240,
                 f"Invalid ARC resource name in {path.name}/{key:08X}")
            raw_name = arc[at:name_end]
            try:
                raw_name.decode("ascii")
            except UnicodeDecodeError as exc:
                raise ValueError(f"Non-ASCII resource name in {path.name}/{key:08X}") from exc
            at = name_end + 1
            fail(at + 8 <= size, f"Truncated ARC timestamp in {path.name}/{key:08X}")
            at += 8
            previous_key = key
        fail(size - at < 32 and not any(arc[at:]),
             f"Unexpected ARC footer tail: {path.name}")
        return {"records": count, "directory_offset": directory, "bytes": size}


def build_map() -> bytes:
    payload = MAP_HEADER + b"".join(name.encode("ascii") + b"\n" for name in ARCHIVE_NAMES)
    fail(len(payload) < 512, "Category=11 map exceeds runtime's 512-byte limit")
    return payload


def stage(archive_dir: Path, manifest_path: Path, output: Path) -> dict:
    archive_dir = archive_dir.resolve(strict=True)
    manifest_path = manifest_path.resolve(strict=True)
    output = output.resolve()
    fail(not output.exists(), "Output already exists; staging is never in-place")
    fail(output != archive_dir and archive_dir not in output.parents and output not in archive_dir.parents,
         "Output must not overlap the authenticated source directory")
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    fail(manifest.get("generation") == GENERATION,
         "Only the authenticated Advance485 generation is accepted")
    fail(manifest.get("installation_approved") is False and
         manifest.get("runtime_verified") is False,
         "Unexpected Advance485 acceptance flags; inspect manifest before staging")
    expected = manifest.get("archive_files")
    fail(isinstance(expected, dict), "Advance485 manifest has no archive_files inventory")
    required_names = set(ARCHIVE_NAMES) | {"index.ind"}
    fail(set(expected) == required_names,
         "Advance485 manifest must contain exactly the 19 ARC files and index.ind")

    sources = {}
    for name in sorted(required_names):
        path = archive_dir / name
        row = expected[name]
        fail(path.is_file() and not path.is_symlink(), f"Missing/non-regular source: {name}")
        fail(path.stat().st_size == row.get("bytes"), f"Source size mismatch: {name}")
        fail(sha256_file(path) == row.get("sha256"), f"Source SHA-256 mismatch: {name}")
        sources[name] = path

    groups = parse_pc_index(sources["index.ind"].read_bytes())
    rows_by_group = {name: rows for name, rows in groups}
    expected_groups = {group for group, _ in ARCHIVES}
    actual_nonempty = {name for name, rows in groups if rows}
    fail(actual_nonempty == expected_groups,
         f"IND non-empty groups differ: missing={sorted(expected_groups-actual_nonempty)}, "
         f"unexpected={sorted(actual_nonempty-expected_groups)}")

    audits = {}
    total = sources["index.ind"].stat().st_size
    for group, filename in ARCHIVES:
        audits[filename] = validate_arc(sources[filename], rows_by_group[group])
        total += audits[filename]["bytes"]
        fail(expected[filename].get("records") == audits[filename]["records"],
             f"Manifest record census mismatch: {filename}")
    fail(total == manifest.get("bytes"), "Total 20-file size differs from Advance485 manifest")

    stage_root = output / "HulkBridge"
    data_root = stage_root / "Data"
    data_root.mkdir(parents=True)
    try:
        for name in sorted(required_names):
            destination = data_root / name
            shutil.copyfile(sources[name], destination)
            fail(destination.stat().st_size == expected[name]["bytes"] and
                 sha256_file(destination) == expected[name]["sha256"],
                 f"Staged byte verification failed: {name}")
        map_bytes = build_map()
        (stage_root / "HulkBridge.map").write_bytes(map_bytes)
        config = (
            "; Merge this section into HulkBridge.ini or HulkPC.ini, according to the ASI build.\n"
            "[ResourceBridge]\nEnableResourceBridge=1\nCategory=11\n"
        )
        (stage_root / "ResourceBridge.ini.example").write_text(config, encoding="ascii", newline="\n")
        report = {
            "format": "HulkBridge-Retail-Sidecar-v1",
            "generation": GENERATION,
            "category": 11,
            "archive_count": 19,
            "index": "index.ind",
            "map_bytes": len(map_bytes),
            "total_bytes": total,
            "source_manifest": manifest_path.name,
            "files": {name: expected[name] for name in sorted(required_names)},
            "archive_validation": audits,
            "source_conversion_repeated": False,
            "assets_copied_byte_identically": True,
            "runtime_verified": False,
            "installation_approved": False,
        }
        (stage_root / "stage-report.json").write_text(
            json.dumps(report, indent=2) + "\n", encoding="utf-8"
        )
    except Exception:
        shutil.rmtree(output, ignore_errors=True)
        raise
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive-dir", type=Path, required=True,
                        help="Directory holding exact Advance485 19 ARC + index.ind outputs")
    parser.add_argument("--manifest", type=Path, required=True,
                        help="Advance485 manifest485.json")
    parser.add_argument("--output", type=Path, required=True,
                        help="New output directory; must not already exist")
    args = parser.parse_args()
    report = stage(args.archive_dir, args.manifest, args.output)
    print(json.dumps({k: report[k] for k in (
        "generation", "category", "archive_count", "map_bytes", "total_bytes",
        "runtime_verified", "installation_approved"
    )}, indent=2))
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        raise SystemExit(f"ERROR: {exc}")
