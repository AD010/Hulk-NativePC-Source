#!/usr/bin/env python3
"""Hulk 2008 EoR: extract exact named resources via verified index hash.

Original assets are user-owned and PRIVATE. This tool must not put their
payloads or decrypted XEX into the public source-only GitHub repository.

Example, from an external private working directory:
  python ci/hulk_eor_extract_named_assets.py \
    --index indexPC.ind --archive 'Fonts=FONTS(1).ARC' \
    --name 'Fonts:font_clean' --out-dir D:/PrivateHulk/ui_pc

Xbox, same resource ID but different payload:
  python ci/hulk_eor_extract_named_assets.py \
    --index indexXBOX360.ind --archive 'Fonts=FONTS.ARC' \
    --name 'Fonts:font_clean' --out-dir D:/PrivateHulk/ui_xbox

Resources are *raw*, not automatically decoded as DDS/PNG/FDF.
QuickBMS: incredible_hulk_2008.bms by aluigi is an alternative ARC
extractor (known from the 2019 Hulk index.ind thread).
"""
from __future__ import annotations

import argparse
from contextlib import ExitStack
import hashlib
import os
import tempfile
import json
from pathlib import Path
import re
import zlib

from audit_hulk_pc_x360_ui_assets import parse_index

REPOSITORY_ROOT = Path(__file__).resolve().parents[1]
MAX_RESOURCE = 256 << 20
CATEGORIES = re.compile(r"^[A-Za-z][A-Za-z0-9]{0,48}$")
SAFE_NAME = re.compile(r"^[A-Za-z0-9_.-]{1,128}$")


def resource_hash(name: str) -> str:
    """CRC32(ASCII uppercase name), verified against three EoR dataset IDs."""
    if not SAFE_NAME.fullmatch(name):
        raise ValueError("EoR asset name must be ASCII and have no path separators")
    normalized = name.upper()
    # EoR serialized _app_ uses type-tagged links (TXFL..., LFXT...),
    # while both ARC indexes hash the base ui_* name, not the 4-char
    # type tag. This was proven against five original PC/Xbox index
    # records: menuitems, menubands, WASD, Xbox A and left mouse button.
    if normalized.startswith(("TXFLUI_", "LFXTUI_")):
        normalized = normalized[4:]
    return f"{zlib.crc32(normalized.encode('ascii')) & 0xFFFFFFFF:08X}"


def labeled(value: str) -> tuple[str, str]:
    if "=" not in value:
        raise argparse.ArgumentTypeError("Expected Category=archive-path")
    category, path = value.split("=", 1)
    if not CATEGORIES.fullmatch(category) or not path:
        raise argparse.ArgumentTypeError("Invalid Category=archive-path")
    return category, path


def selector(value: str) -> tuple[str, str]:
    if ":" not in value:
        raise argparse.ArgumentTypeError("Expected Category:resource_name")
    category, name = value.split(":", 1)
    if not CATEGORIES.fullmatch(category) or not SAFE_NAME.fullmatch(name):
        raise argparse.ArgumentTypeError("Invalid resource selector")
    return category, name


def extract(index_file: Path, archives: dict[str, Path],
            requests: list[tuple[str, str]], out_dir: Path,
            max_resource: int = MAX_RESOURCE, *,
            all_categories: tuple[str, ...] = ()) -> dict:
    # Explicit private destination; no accidental publication to Git.
    out = out_dir.resolve()
    if out == REPOSITORY_ROOT or REPOSITORY_ROOT in out.parents:
        raise ValueError("Never extract copyrighted game assets inside public source repository")
    if max_resource <= 0 or max_resource > (1 << 30):
        raise ValueError("Unreasonable per-resource cap")
    index_bytes = index_file.read_bytes()
    index = parse_index(index_bytes)
    groups = index["groups"]
    result = {
        "endianness": index["endianness"],
        "index_sha256": hashlib.sha256(index_bytes).hexdigest(),
        "records": [], "asset_bytes_embedded": False,
    }
    # A whole-category export preserves unknown IDs as hashes, not invented
    # names or file extensions. Named selections override the unknown label.
    selections: dict[tuple[str, str], str | None] = {}
    tables = {category: {row["hash"]: row for row in records}
              for category, records in groups.items()}
    for category in all_categories:
        if not CATEGORIES.fullmatch(category) or category not in tables:
            raise ValueError(f"Archive category not present in index: {category}")
        for digest in tables[category]:
            selections[(category, digest)] = None
    for category, name in requests:
        if not CATEGORIES.fullmatch(category) or category not in tables:
            raise ValueError(f"Archive category not present in index: {category}")
        digest = resource_hash(name)
        if digest not in tables[category]:
            raise LookupError(f"No {category} index entry for {name!r} ({digest})")
        key = (category, digest)
        if selections.get(key) is None:
            selections[key] = name

    if not selections:
        raise ValueError("No resource records selected")
    # Hold one open handle per archive. Validate every selected range
    # against that exact file before writing any output.
    with ExitStack() as stack:
        sources = {}
        entries = []
        for (category, digest), name in sorted(selections.items()):
            if category not in archives:
                raise ValueError(f"Missing private .ARC for {category}")
            row = tables[category][digest]
            if row["size"] > max_resource or row["size"] <= 0:
                raise ValueError(f"Unsupported resource size for {category}:{digest}")
            archive = archives[category].resolve()
            if archive not in sources:
                if not archive.is_file():
                    raise FileNotFoundError(archive)
                src = stack.enter_context(archive.open("rb"))
                sources[archive] = (src, os.fstat(src.fileno()).st_size)
            src, size = sources[archive]
            if row["offset"] < 4 or row["offset"] + row["size"] > size:
                raise ValueError(f"Out-of-bounds resource in {archive.name}")
            destination = out / category / (digest + ".bin")
            if destination.resolve() != destination or out not in destination.resolve().parents:
                raise ValueError("Resource output may not traverse a symbolic link")
            entries.append((category, name, digest, row, archive, src, destination))
        for category, name, digest, row, archive, src, destination in entries:
            destination.parent.mkdir(parents=True, exist_ok=True)
            h = hashlib.sha256()
            # Commit each complete resource atomically; a truncated source
            # never leaves a partial resource masquerading as a finished file.
            temporary = None
            try:
                with tempfile.NamedTemporaryFile(dir=destination.parent,
                        prefix=".eor-", suffix=".tmp", delete=False) as dest:
                    temporary = Path(dest.name)
                    src.seek(row["offset"])
                    remain = row["size"]
                    while remain:
                        block = src.read(min(remain, 1 << 20))
                        if not block:
                            raise IOError("Truncated resource despite earlier bounds check")
                        dest.write(block)
                        h.update(block)
                        remain -= len(block)
                os.replace(temporary, destination)
            finally:
                if temporary is not None:
                    temporary.unlink(missing_ok=True)
            result["records"].append({
                "category": category, "source_name": name,
                "hash": digest, "size": row["size"],
                "archive": archive.name, "archive_offset": row["offset"],
                "reserved": row["reserved"],
                "sha256": h.hexdigest(),
                "relative_private_file": f"{category}/{digest}.bin",
                "payload_format_verified": False,
            })
    return result


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--index", required=True, type=Path)
    ap.add_argument("--archive", action="append", default=[], type=labeled,
                    help="Category=path to original archive; repeat per category")
    ap.add_argument("--name", action="append", default=[], type=selector,
                    help="Category:original_asset_name; repeated")
    ap.add_argument("--all-category", action="append", default=[],
                    help="Extract every indexed record in this mapped category")
    ap.add_argument("--all-mapped", action="store_true",
                    help="Extract every indexed record in every explicitly mapped archive")
    ap.add_argument("--out-dir", required=True, type=Path,
                    help="PRIVATE folder outside public source checkout")
    ap.add_argument("--json", type=Path, help="Optional sanitized report")
    args = ap.parse_args()
    mapped = {k: Path(v) for k, v in args.archive}
    if len(mapped) != len(args.archive):
        ap.error("Duplicate --archive category")
    categories = tuple(dict.fromkeys(args.all_category +
                       (list(mapped) if args.all_mapped else [])))
    if not args.name and not categories:
        ap.error("Provide --name, --all-category or --all-mapped")
    report = extract(args.index, mapped, args.name, args.out_dir,
                     all_categories=categories)
    text = json.dumps(report, indent=2, ensure_ascii=False)
    if args.json:
        args.json.write_text(text + "\n", encoding="utf-8")
    print(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
