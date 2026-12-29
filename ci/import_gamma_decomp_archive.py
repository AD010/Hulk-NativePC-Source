#!/usr/bin/env python3
"""SHA-pinned, metadata-only importer for the Project GAMMA Hulk decomp ZIP.

Only functions.tsv, names/function_names.tsv and missing_values.tsv are read.
The GAMMA-build-specific addresses.bin and all executable/source payloads are
intentionally excluded. PPC addresses must be revalidated against the pinned
USA XEX and callsites before being used as implementation evidence.
"""
from __future__ import annotations
import argparse
import collections
import csv
import hashlib
import io
import json
from pathlib import Path, PurePosixPath
import sys
import zipfile

EXPECTED_SHA256 = "96379f47ee2c9f8926ac22f3b29e9e13d7c5436d4a4362139c3408890558aec6"
SCHEMAS = {
    "functions.tsv": ("function", "address", "size", "status", "file", "game_name", "description", "draft_similarity_percent"),
    "names/function_names.tsv": ("address", "name", "evidence"),
    "missing_values.tsv": ("function", "call_address", "register", "problem"),
}

class ImportError(ValueError):
    pass

def _hex(value: str) -> int:
    try:
        result = int(value.strip().removeprefix("0x").removeprefix("0X"), 16)
    except ValueError as exc:
        raise ImportError(f"Invalid PPC address: {value!r}") from exc
    if not 0 <= result <= 0xFFFFFFFF:
        raise ImportError(f"PPC address outside 32-bit range: {value!r}")
    return result

def _tsv(data: bytes, name: str, required: tuple[str, ...]) -> list[dict[str, str]]:
    try:
        reader = csv.DictReader(io.StringIO(data.decode("utf-8-sig"), newline=""), delimiter="\t", quoting=csv.QUOTE_NONE, strict=True)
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

def load_archive(path: Path, expected_sha256: str = EXPECTED_SHA256) -> dict:
    path = path.expanduser().resolve()
    if not path.is_file() or path.stat().st_size > 64 * 1024 * 1024:
        raise ImportError("Archive is missing or exceeds 64 MiB")
    actual = hashlib.sha256(path.read_bytes()).hexdigest()
    if actual != expected_sha256.lower():
        raise ImportError(f"SHA-256 mismatch: expected {expected_sha256}, got {actual}")
    try:
        with zipfile.ZipFile(path) as archive:
            infos = archive.infolist()
            names = set()
            total = 0
            for info in infos:
                p = PurePosixPath(info.filename)
                if not info.filename or "\\" in info.filename or p.is_absolute() or ".." in p.parts:
                    raise ImportError(f"Unsafe ZIP path: {info.filename!r}")
                if info.filename in names:
                    raise ImportError(f"Duplicate ZIP member: {info.filename}")
                names.add(info.filename)
                if info.flag_bits & 1 or info.file_size > 512 * 1024 * 1024:
                    raise ImportError(f"Encrypted/oversized ZIP member: {info.filename}")
                total += info.file_size
            if total > 2 * 1024 * 1024 * 1024:
                raise ImportError("Expanded ZIP exceeds 2 GiB limit")
            tables = {}
            for suffix, fields in SCHEMAS.items():
                matches = [i for i in infos if i.filename == suffix or i.filename.endswith("/" + suffix)]
                if len(matches) != 1 or matches[0].file_size > 64 * 1024 * 1024:
                    raise ImportError(f"Expected one metadata table <=64 MiB: {suffix}")
                tables[suffix] = _tsv(archive.read(matches[0]), suffix, fields)
    except zipfile.BadZipFile as exc:
        raise ImportError(f"Invalid ZIP: {exc}") from exc

    names_by_address = collections.defaultdict(list)
    evidence_by_address = collections.defaultdict(list)
    for row in tables["names/function_names.tsv"]:
        address = _hex(row["address"])
        for column, output in (("name", names_by_address), ("evidence", evidence_by_address)):
            value = row[column].strip()
            if value and value not in output[address]:
                output[address].append(value)
    missing_by_function = collections.defaultdict(list)
    for row in tables["missing_values.tsv"]:
        key = row["function"].strip()
        if not key:
            raise ImportError("Empty function ID in missing_values.tsv")
        missing_by_function[key].append({k: row[k].strip() for k in ("call_address", "register", "problem")})

    records = []
    status_counts = collections.Counter()
    addresses, warned, function_ids = set(), set(), set()
    matched_count = draft_count = named_count = total_bytes = matched_bytes = 0
    for line, row in enumerate(tables["functions.tsv"], 2):
        fid, status = row["function"].strip(), row["status"].strip()
        if not fid or not status:
            raise ImportError(f"Empty function ID/status at functions.tsv line {line}")
        function_ids.add(fid)
        address = _hex(row["address"])
        try:
            size = int(row["size"], 0) if row["size"].strip().lower().startswith("0x") else int(row["size"], 10)
        except ValueError as exc:
            raise ImportError(f"Invalid function size at functions.tsv line {line}") from exc
        if size < 0:
            raise ImportError(f"Negative function size at functions.tsv line {line}")
        labels = []
        for label in [row["game_name"], *names_by_address[address]]:
            label = label.strip()
            if label and label not in labels:
                labels.append(label)
        notes = missing_by_function[fid]
        status_counts[status] += 1
        addresses.add(address)
        total_bytes += size
        if status.startswith("matched"):
            matched_count += 1
            matched_bytes += size
        if "draft" in status.casefold():
            draft_count += 1
        if labels:
            named_count += 1
        if notes:
            warned.add(fid)
        records.append({
            "function": fid, "ppc_address": f"0x{address:08X}", "size_bytes": size,
            "status": status, "game_name": row["game_name"].strip(), "names": labels,
            "description": row["description"].strip(), "source_file": row["file"].strip(),
            "draft_similarity_percent": row["draft_similarity_percent"].strip(),
            "evidence": evidence_by_address[address], "missing_values": notes,
        })
    summary = {
        "function_rows": len(records), "unique_ppc_addresses": len(addresses),
        "matched_functions": matched_count, "draft_functions": draft_count,
        "named_functions": named_count, "missing_value_rows": len(tables["missing_values.tsv"]),
        "functions_with_register_warnings": len(warned),
        "missing_value_function_ids_without_function_row": sorted(set(missing_by_function) - function_ids),
        "total_function_bytes": total_bytes, "matched_function_bytes": matched_bytes,
        "matched_code_size_percent": round(100 * matched_bytes / total_bytes, 4) if total_bytes else 0.0,
    }
    return {
        "format": "hulk-gamma-decomp-metadata-v1",
        "source": {"archive_name": path.name, "archive_sha256": actual},
        "summary": summary, "status_counts": dict(sorted(status_counts.items())), "functions": records,
        "address_warning": "GAMMA addresses.bin RVAs are intentionally not imported. Revalidate each PPC address against the authenticated USA XEX, callers and ABI.",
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
        print("GAMMA executable RVAs were not imported.")
        return 0
    except (OSError, ValueError, ImportError, zipfile.BadZipFile) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2

if __name__ == "__main__":
    raise SystemExit(main())
