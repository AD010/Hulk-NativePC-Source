#!/usr/bin/env python3
"""SHA-pinned, metadata-only importer for the Project GAMMA Hulk decomp ZIP.

Only functions.tsv, names/function_names.tsv and missing_values.tsv are read.
The GAMMA-build-specific addresses.bin and executable/source payloads are
intentionally excluded. Source file members are checked for safe paths and
existence but their contents are never extracted or read.
"""
from __future__ import annotations

import argparse
import collections
import csv
import hashlib
import io
import json
import math
from pathlib import Path, PurePosixPath
import re
import sys
import zipfile

EXPECTED_SHA256 = "96379f47ee2c9f8926ac22f3b29e9e13d7c5436d4a4362139c3408890558aec6"
GAMMA_SOURCE_XEX_SIZE = 17_055_744
GAMMA_SOURCE_XEX_SHA256 = "0d99a3df3d4947d2af0c85971e9ffe894fc4aa96d115c41c8b3226f139a8d5ad"
PINNED_NATIVEPC_XEX_SHA256 = "346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0"

SCHEMAS = {
    "functions.tsv": ("function", "address", "size", "status", "file", "game_name", "description", "draft_similarity_percent"),
    "names/function_names.tsv": ("address", "name", "evidence"),
    "missing_values.tsv": ("function", "call_address", "register", "problem"),
}
GAME_CATEGORIES = frozenset({"matched", "matched_parent_emitted", "draft", "open"})
_MATCHED_PARENT_STATUS = "matched (emitted by its parent)"
_JUMP_TARGET_RE = re.compile(r"Jumps to fn_([0-9A-Fa-f]{8})$")


class ImportError(ValueError):
    pass


def _hex(value: str) -> int:
    text = value.strip()
    if not text:
        raise ImportError(f"Invalid PPC address: {value!r}")
    try:
        result = int(text.removeprefix("0x").removeprefix("0X"), 16)
    except ValueError as exc:
        raise ImportError(f"Invalid PPC address: {value!r}") from exc
    if not 0 <= result <= 0xFFFFFFFF:
        raise ImportError(f"PPC address outside 32-bit range: {value!r}")
    return result


def _tsv(data: bytes, name: str, required: tuple[str, ...]) -> list[dict[str, str]]:
    try:
        reader = csv.DictReader(
            io.StringIO(data.decode("utf-8-sig"), newline=""),
            delimiter="\t", quoting=csv.QUOTE_NONE, strict=True,
        )
        headers = reader.fieldnames or []
        if len(headers) != len(set(headers)):
            raise ImportError(f"Duplicate headers in {name}")
        absent = sorted(set(required) - set(headers))
        if absent:
            raise ImportError(f"Missing headers in {name}: {', '.join(absent)}")
        rows = []
        for row in reader:
            if None in row or any(value is None for value in row.values()):
                raise ImportError(f"Malformed row in {name} near line {reader.line_num}")
            rows.append(dict(row))
        return rows
    except (UnicodeDecodeError, csv.Error) as exc:
        raise ImportError(f"Cannot parse {name}: {exc}") from exc


def _validate_relative_source_path(value: str, line: int) -> None:
    path = PurePosixPath(value)
    if (
        not value
        or "\\" in value
        or path.is_absolute()
        or ".." in path.parts
        or "." in path.parts
        or str(path) != value
    ):
        raise ImportError(f"Unsafe function source path at line {line}: {value!r}")


def _classify_row(
    status: str, source_file: str, similarity: str, description: str, line: int
) -> tuple[str, float | None, str | None]:
    if status == "matched":
        if not source_file.startswith("matched/") or similarity:
            raise ImportError(f"Matched row has inconsistent file/similarity at line {line}")
        return "matched", None, None
    if status == _MATCHED_PARENT_STATUS:
        if source_file or similarity:
            raise ImportError(f"Parent-emitted row must not name a separate file at line {line}")
        return "matched_parent_emitted", None, None
    if status == "open":
        if source_file:
            if not source_file.startswith("drafts/") or not similarity:
                raise ImportError(f"Draft row needs drafts/ file and similarity at line {line}")
            try:
                value = float(similarity)
            except ValueError as exc:
                raise ImportError(f"Invalid draft similarity at line {line}: {similarity!r}") from exc
            if not math.isfinite(value) or not 0.0 <= value <= 100.0:
                raise ImportError(f"Draft similarity outside 0..100 at line {line}: {similarity!r}")
            return "draft", value, None
        if similarity:
            raise ImportError(f"Open row has similarity without draft file at line {line}")
        return "open", None, None
    if status in ("library", "jump stub"):
        if source_file or similarity:
            raise ImportError(f"{status} row must not carry code file/similarity at line {line}")
        target = None
        if status == "jump stub":
            match = _JUMP_TARGET_RE.fullmatch(description)
            if match:
                target = f"0x{int(match.group(1), 16):08X}"
        return ("library" if status == "library" else "jump_stub"), None, target
    raise ImportError(f"Unsupported status at functions.tsv line {line}: {status!r}")


def load_archive(path: Path, expected_sha256: str = EXPECTED_SHA256) -> dict:
    path = path.expanduser().resolve()
    if not path.is_file() or path.stat().st_size > 64 * 1024 * 1024:
        raise ImportError("Archive is missing or exceeds 64 MiB")
    actual = hashlib.sha256(path.read_bytes()).hexdigest()
    if actual != expected_sha256.lower():
        raise ImportError(f"SHA-256 mismatch: expected {expected_sha256}, got {actual}")

    tables = {}
    member_names: set[str] = set()
    root_prefix = ""
    try:
        with zipfile.ZipFile(path) as archive:
            infos = archive.infolist()
            names = set()
            total = 0
            for info in infos:
                member = PurePosixPath(info.filename)
                if (
                    not info.filename
                    or "\\" in info.filename
                    or member.is_absolute()
                    or ".." in member.parts
                ):
                    raise ImportError(f"Unsafe ZIP path: {info.filename!r}")
                if info.filename in names:
                    raise ImportError(f"Duplicate ZIP member: {info.filename}")
                names.add(info.filename)
                if info.flag_bits & 1 or info.file_size > 512 * 1024 * 1024:
                    raise ImportError(f"Encrypted/oversized ZIP member: {info.filename}")
                total += info.file_size
            if total > 2 * 1024 * 1024 * 1024:
                raise ImportError("Expanded ZIP exceeds 2 GiB limit")
            member_names = names

            for suffix, fields in SCHEMAS.items():
                matches = [
                    info for info in infos
                    if info.filename == suffix or info.filename.endswith("/" + suffix)
                ]
                if len(matches) != 1 or matches[0].file_size > 64 * 1024 * 1024:
                    raise ImportError(f"Expected one metadata table <=64 MiB: {suffix}")
                tables[suffix] = _tsv(archive.read(matches[0]), suffix, fields)

            function_members = [
                info.filename for info in infos
                if info.filename == "functions.tsv" or info.filename.endswith("/functions.tsv")
            ]
            if len(function_members) != 1:
                raise ImportError("Expected exactly one functions.tsv member")
            root_prefix = function_members[0][:-len("functions.tsv")]
    except zipfile.BadZipFile as exc:
        raise ImportError(f"Invalid ZIP: {exc}") from exc

    names_by_address = collections.defaultdict(list)
    evidence_by_address = collections.defaultdict(list)
    named_addresses = set()
    for row in tables["names/function_names.tsv"]:
        address = _hex(row["address"])
        named_addresses.add(address)
        for column, output in (("name", names_by_address), ("evidence", evidence_by_address)):
            value = row[column].strip()
            if value and value not in output[address]:
                output[address].append(value)

    missing_by_function = collections.defaultdict(list)
    for row in tables["missing_values.tsv"]:
        key = row["function"].strip()
        if not key:
            raise ImportError("Empty function ID in missing_values.tsv")
        _hex(row["call_address"])
        missing_by_function[key].append({
            key: row[key].strip() for key in ("call_address", "register", "problem")
        })

    records = []
    status_counts = collections.Counter()
    category_counts = collections.Counter()
    category_bytes = collections.Counter()
    addresses, warned, function_ids = set(), set(), set()
    named_count = 0

    for line, row in enumerate(tables["functions.tsv"], 2):
        function_id = row["function"].strip()
        status = row["status"].strip()
        if not function_id or not status:
            raise ImportError(f"Empty function ID/status at functions.tsv line {line}")
        if function_id in function_ids:
            raise ImportError(f"Duplicate function ID at functions.tsv line {line}: {function_id}")
        function_ids.add(function_id)

        address = _hex(row["address"])
        if address in addresses:
            raise ImportError(f"Duplicate PPC address at functions.tsv line {line}: 0x{address:08X}")
        addresses.add(address)
        try:
            size_text = row["size"].strip()
            size = int(size_text, 0) if size_text.lower().startswith("0x") else int(size_text, 10)
        except ValueError as exc:
            raise ImportError(f"Invalid function size at functions.tsv line {line}") from exc
        if size <= 0 or address + size > 0x100000000:
            raise ImportError(f"Function size out of bounds at functions.tsv line {line}: {size}")

        source_file = row["file"].strip()
        similarity = row["draft_similarity_percent"].strip()
        description = row["description"].strip()
        if source_file:
            _validate_relative_source_path(source_file, line)
        category, similarity_value, jump_target = _classify_row(
            status, source_file, similarity, description, line
        )
        if source_file and root_prefix + source_file not in member_names:
            raise ImportError(f"Referenced source member absent at line {line}: {source_file}")

        labels = []
        for label in [row["game_name"], *names_by_address[address]]:
            label = label.strip()
            if label and label not in labels:
                labels.append(label)
        notes = missing_by_function[function_id]
        status_counts[status] += 1
        category_counts[category] += 1
        category_bytes[category] += size
        if labels:
            named_count += 1
        if notes:
            warned.add(function_id)
        records.append({
            "function": function_id,
            "ppc_address": f"0x{address:08X}",
            "size_bytes": size,
            "status": status,
            "category": category,
            "game_name": row["game_name"].strip(),
            "names": labels,
            "description": description,
            "source_file": source_file,
            "draft_similarity_percent": similarity,
            "draft_similarity_value": similarity_value,
            "jump_target": jump_target,
            "evidence": evidence_by_address[address],
            "missing_values": notes,
        })

    ordered = sorted(
        ((int(r["ppc_address"], 16), int(r["size_bytes"]), r["function"]) for r in records),
        key=lambda item: item[0],
    )
    previous_end = -1
    for address, size, function_id in ordered:
        if address < previous_end:
            raise ImportError(f"Overlapping function interval at {function_id}: 0x{address:08X}")
        previous_end = address + size

    matched_count = category_counts["matched"] + category_counts["matched_parent_emitted"]
    game_functions = sum(category_counts[c] for c in GAME_CATEGORIES)
    game_bytes = sum(category_bytes[c] for c in GAME_CATEGORIES)
    matched_bytes = category_bytes["matched"] + category_bytes["matched_parent_emitted"]
    total_bytes = sum(category_bytes.values())
    summary = {
        "function_rows": len(records),
        "archive_function_rows": len(records),
        "unique_ppc_addresses": len(addresses),
        "game_functions": game_functions,
        "matched_functions": matched_count,
        "matched_standalone_functions": category_counts["matched"],
        "matched_parent_emitted_functions": category_counts["matched_parent_emitted"],
        "draft_functions": category_counts["draft"],
        "open_without_draft_functions": category_counts["open"],
        "open_status_functions": category_counts["draft"] + category_counts["open"],
        "library_functions": category_counts["library"],
        "jump_stub_functions": category_counts["jump_stub"],
        "named_functions": named_count,
        "missing_value_rows": len(tables["missing_values.tsv"]),
        "functions_with_register_warnings": len(warned),
        "missing_value_function_ids_without_function_row": sorted(set(missing_by_function) - function_ids),
        "function_name_addresses_without_function_row": len(named_addresses - addresses),
        "total_function_bytes": total_bytes,
        "game_function_bytes": game_bytes,
        "library_function_bytes": category_bytes["library"],
        "jump_stub_bytes": category_bytes["jump_stub"],
        "matched_function_bytes": matched_bytes,
        "matched_code_size_percent": round(100 * matched_bytes / game_bytes, 4) if game_bytes else 0.0,
    }
    return {
        "format": "hulk-gamma-decomp-metadata-v2",
        "source": {
            "archive_name": path.name,
            "archive_sha256": actual,
            "gamma_source_xex_size": GAMMA_SOURCE_XEX_SIZE,
            "gamma_source_xex_sha256": GAMMA_SOURCE_XEX_SHA256,
            "pinned_nativepc_xex_sha256": PINNED_NATIVEPC_XEX_SHA256,
            "same_default_xex_file_hash": GAMMA_SOURCE_XEX_SHA256 == PINNED_NATIVEPC_XEX_SHA256,
            "metadata_only": True,
        },
        "summary": summary,
        "status_counts": dict(sorted(status_counts.items())),
        "category_counts": dict(sorted(category_counts.items())),
        "functions": records,
        "address_warning": (
            "GAMMA addresses.bin RVAs are intentionally not imported. Source C++/draft "
            "members were verified for existence only and never read. Revalidate each "
            "PPC address against the authenticated USA XEX, callers and ABI."
        ),
        "xex_warning": (
            "GAMMA's source default.xex SHA-256 differs from NativePC's pinned USA XEX "
            "SHA-256. Spot-checked entry addresses align, but per-function byte/ABI "
            "equivalence is not established by this importer."
        ),
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--json-out", type=Path)
    parser.add_argument("--expected-sha256", default=EXPECTED_SHA256)
    parser.add_argument("--replace", action="store_true")
    args = parser.parse_args(argv)
    try:
        result = load_archive(args.archive, args.expected_sha256)
        if args.json_out:
            output = args.json_out.expanduser().resolve()
            source = args.archive.expanduser().resolve()
            if output == source:
                raise ImportError("Output path must not overwrite the source archive")
            if output.exists() and not args.replace:
                raise FileExistsError(f"{output} exists; pass --replace")
            output.parent.mkdir(parents=True, exist_ok=True)
            output.write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
            print(f"json_index={output}")
        print(json.dumps(result["summary"], ensure_ascii=False, sort_keys=True))
        print("GAMMA executable RVAs and source bodies were not imported.")
        return 0
    except (OSError, ValueError, ImportError, zipfile.BadZipFile) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
