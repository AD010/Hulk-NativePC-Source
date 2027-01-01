#!/usr/bin/env python3
"""Audit every function and variable import record in the authenticated HULKPC01 USA image."""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import struct
import sys
from collections import defaultdict
from pathlib import Path

MAGIC = b"HULKPC01"
VERSION = 2
MAX_HEADER = 2 << 20
MAX_IMAGE = 512 << 20
MAX_RECORDS = 65536
MAX_IMPORTS = 1 << 20
MAX_STRING = 1024

LIBRARY_MACROS = {
    "xboxkrnl.exe": {"KERNEL_EXPORT", "KERNEL_DATA"},
    "xam.xex": {"XAM_EXPORT", "XAM_DATA"},
    "xbdm.xex": {"XBDM_EXPORT", "XBDM_DATA"},
}

# The exact unresolved module/ordinal pairs left after the source-backed
# backports in this CMake profile. Any new or unexpectedly resolved pair
# forces a review instead of allowing the candidate to ship silently.
EXPECTED_MISSING = {
    ("xam.xex", 0x003D), ("xam.xex", 0x004D), ("xam.xex", 0x004E),
    ("xam.xex", 0x004F), ("xam.xex", 0x0023), ("xam.xex", 0x001F),
    ("xam.xex", 0x026A), ("xam.xex", 0x0267), ("xam.xex", 0x0266),
    ("xam.xex", 0x025D), ("xam.xex", 0x0263), ("xam.xex", 0x02BE),
    ("xam.xex", 0x02C2), ("xam.xex", 0x02C3), ("xam.xex", 0x01D7),
    ("xboxkrnl.exe", 0x01A2), ("xboxkrnl.exe", 0x01C8),
    ("xboxkrnl.exe", 0x007F), ("xboxkrnl.exe", 0x01FD),
}


class AuditError(ValueError):
    pass


class Reader:
    def __init__(self, data: bytes):
        self.data = data
        self.at = 0

    def take(self, size: int) -> bytes:
        if size < 0 or self.at > len(self.data) or size > len(self.data) - self.at:
            raise AuditError(f"truncated HULKPC01 image at byte offset 0x{self.at:X}")
        out = self.data[self.at:self.at + size]
        self.at += size
        return out

    def u8(self) -> int:
        return self.take(1)[0]

    def u16(self) -> int:
        return struct.unpack("<H", self.take(2))[0]

    def u32(self) -> int:
        return struct.unpack("<I", self.take(4))[0]

    def blob(self, maximum: int) -> bytes:
        size = self.u32()
        if size > maximum:
            raise AuditError(f"HULKPC01 blob exceeds bound: {size}")
        return self.take(size)

    def string(self) -> str:
        size = self.u32()
        if size > MAX_STRING:
            raise AuditError(f"HULKPC01 string exceeds {MAX_STRING} bytes")
        try:
            value = self.take(size).decode("utf-8")
        except UnicodeDecodeError as error:
            raise AuditError("HULKPC01 contains a non-UTF-8 metadata string") from error
        if "\0" in value:
            raise AuditError("HULKPC01 string contains an embedded NUL")
        return value

    def count(self, maximum: int, name: str) -> int:
        value = self.u32()
        if value > maximum:
            raise AuditError(f"{name} count exceeds bound: {value}")
        return value


def decode_image(data: bytes, expected_sha1: str) -> dict:
    if len(data) > 768 << 20:
        raise AuditError("HULKPC01 file exceeds 768 MiB bound")
    r = Reader(data)
    if r.take(8) != MAGIC:
        raise AuditError("HULKPC01 magic mismatch")
    if r.u32() != VERSION:
        raise AuditError("unsupported HULKPC01 version")
    image_sha1 = r.take(40).decode("ascii", errors="strict")
    if not re.fullmatch(r"[0-9a-f]{40}", image_sha1):
        raise AuditError("embedded USA SHA-1 field is malformed")
    if image_sha1 != expected_sha1.lower():
        raise AuditError(f"embedded USA image SHA-1 mismatch: {image_sha1}")

    scalars = [r.u32() for _ in range(13)]
    base = scalars[0]
    header = r.blob(MAX_HEADER)
    memory = r.blob(MAX_IMAGE)
    if not base or len(memory) < 4 or base + len(memory) > 0x100000000:
        raise AuditError("embedded guest memory base or extent is invalid")

    for _ in range(r.count(MAX_RECORDS, "PE section")):
        r.string()
        r.u32()  # VA
        r.u32()  # size
        r.u32()  # flags

    for _ in range(r.count(4096, "XDK library")):
        r.string()
        r.u16(); r.u16(); r.u16(); r.u16()

    imports = []
    total_imports = 0
    for _ in range(r.count(4096, "import library")):
        library = r.string().casefold()
        version = r.u32()
        min_version = r.u32()
        count = r.count(MAX_IMPORTS, "import record")
        total_imports += count
        if total_imports > MAX_IMPORTS:
            raise AuditError("total USA import records exceed bound")
        for _ in range(count):
            record = r.u32()
            ordinal = r.u16()
            function = r.u8()
            reserved = r.u8()
            source_word = r.u32()
            if function not in (0, 1) or reserved:
                raise AuditError("invalid serialized XEX import flags")
            offset = record - base
            if offset < 0 or offset > len(memory) - 4:
                raise AuditError(f"import record VA 0x{record:08X} outside guest image")
            record_type = source_word >> 24
            image_word = struct.unpack_from(">I", memory, offset)[0]
            if (source_word != image_word):
                raise AuditError(
                    f"serialized XEX import source word disagrees with retained basefile bytes at 0x{record:08X}"
                )
            if (record_type not in (0, 1) or
                    (source_word & 0xFFFF) != ordinal or
                    (record_type == 1) != bool(function)):
                raise AuditError(
                    f"serialized import metadata disagrees with its original XEX basefile descriptor at 0x{record:08X}"
                )
            imports.append({
                "library": library,
                "ordinal": ordinal,
                "function": bool(function),
                "record_va": record,
                "raw_word": source_word,
            })

    for _ in range(r.count(MAX_RECORDS, "XEX resource")):
        r.string()
        r.u32()
        r.u32()

    if r.at != len(data):
        raise AuditError(f"unexpected trailing HULKPC01 bytes: {len(data) - r.at}")

    return {
        "sha1": image_sha1,
        "base": base,
        "header_bytes": len(header),
        "memory": memory,
        "imports": imports,
    }


def strip_cpp_comments(source: str) -> str:
    token = re.compile(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*.*?\*/', re.DOTALL)
    out = []
    pos = 0
    for match in token.finditer(source):
        out.append(source[pos:match.start()])
        item = match.group(0)
        out.append(item if item.startswith('"') else "\n" * item.count("\n"))
        pos = match.end()
    out.append(source[pos:])
    return "".join(out)


def collect_exports(sdk_root: Path) -> dict[tuple[str, int], list[dict]]:
    runtime = sdk_root / "runtime"
    if not runtime.is_dir():
        raise AuditError(f"SDK runtime directory missing: {runtime}")
    macro_to_library = {
        macro: library
        for library, macros in LIBRARY_MACROS.items()
        for macro in macros
    }
    function_re = re.compile(
        r"\b(?P<macro>KERNEL_EXPORT|XAM_EXPORT|XBDM_EXPORT)\s*"
        r"\(\s*(?P<ordinal>0[xX][0-9A-Fa-f]+|[0-9]+)\s*,\s*"
        r"(?P<name>[A-Za-z_]\w*)\s*\)"
    )
    data_re = re.compile(
        r"\b(?P<macro>KERNEL_DATA|XAM_DATA|XBDM_DATA)\s*"
        r"\(\s*(?P<ordinal>0[xX][0-9A-Fa-f]+|[0-9]+)\s*,\s*"
        r"(?P<name>[A-Za-z_]\w*)\s*,"
    )
    exports: dict[tuple[str, int], list[dict]] = defaultdict(list)
    for path in sorted(runtime.rglob("*.cpp")):
        clean = strip_cpp_comments(path.read_text(encoding="utf-8"))
        rel = path.relative_to(sdk_root).as_posix()
        for regex, kind in ((function_re, "function"), (data_re, "data")):
            for match in regex.finditer(clean):
                macro = match.group("macro")
                exports[(macro_to_library[macro], int(match.group("ordinal"), 0))].append({
                    "kind": kind,
                    "macro": macro,
                    "name": match.group("name"),
                    "source": rel,
                })
    return exports


def audit_image_blob(
    blob: bytes,
    expected_sha1: str,
    sdk_root: Path,
    expected_missing: set[tuple[str, int]] | None = None,
) -> dict:
    image = decode_image(blob, expected_sha1)
    exports = collect_exports(sdk_root)
    if not image["imports"]:
        raise AuditError("USA XEX import library table is empty")

    unresolved = []
    duplicate_exports = []
    for key, entries in sorted(exports.items()):
        if len(entries) > 1:
            duplicate_exports.append({
                "library": key[0],
                "ordinal": f"0x{key[1]:04X}",
                "definitions": entries,
            })
    if duplicate_exports:
        raise AuditError(f"duplicate SDK export registrations: {duplicate_exports[:8]}")

    counts = {
        "total_import_records": len(image["imports"]),
        "function_import_records": sum(x["function"] for x in image["imports"]),
        "variable_import_records": sum(not x["function"] for x in image["imports"]),
    }
    per_key: dict[tuple[str, int], dict] = {}
    for row in image["imports"]:
        key = (row["library"], row["ordinal"])
        if key[0] not in LIBRARY_MACROS:
            raise AuditError(f"unsupported XEX import module: {key[0]}")
        definitions = exports.get(key, [])
        kind_ok = (
            any(x["kind"] == "function" for x in definitions)
            if row["function"]
            else bool(definitions)  # ExportAddress accepts either a data address or a host function thunk.
        )
        group = per_key.setdefault(key, {
            "library": key[0],
            "ordinal": f"0x{key[1]:04X}",
            "function_records": 0,
            "variable_records": 0,
            "records": [],
            "source_exports": definitions,
        })
        if row["function"]:
            group["function_records"] += 1
        else:
            group["variable_records"] += 1
        group["records"].append({
            "record_va": f"0x{row['record_va']:08X}",
            "raw_word": f"0x{row['raw_word']:08X}",
            "kind": "function" if row["function"] else "variable",
        })
        if not kind_ok:
            group["unresolved"] = True

    for key, group in sorted(per_key.items()):
        if group.get("unresolved"):
            unresolved.append(group)

    actual_missing = {(x["library"], int(x["ordinal"], 16)) for x in unresolved}
    expected = EXPECTED_MISSING if expected_missing is None else expected_missing
    if actual_missing != expected:
        fmt = lambda rows: sorted((lib, f"0x{ordinal:04X}") for lib, ordinal in rows)
        raise AuditError(
            "USA import unresolved set changed: "
            f"expected={fmt(expected)} actual={fmt(actual_missing)}"
        )

    counts["unresolved_keys"] = len(unresolved)
    counts["unresolved_function_records"] = sum(x["function_records"] for x in unresolved)
    counts["unresolved_variable_records"] = sum(x["variable_records"] for x in unresolved)
    return {
        "schema": 1,
        "classification": "all XEX function and variable import records cross-referenced to pinned SDK source exports",
        "image_sha1": image["sha1"],
        "guest_base": f"0x{image['base']:08X}",
        "counts": counts,
        "unresolved": unresolved,
        "resolved_import_keys": len(per_key) - len(unresolved),
        "expected_unresolved_keys": [
            {"library": lib, "ordinal": f"0x{ordinal:04X}"}
            for lib, ordinal in sorted(expected)
        ],
        "scope_limits": [
            "Static source declarations and serialized import records are audited; runtime binding is still validated by the exact startup log.",
            "For variable imports, a registered function export is accepted because ExportAddress returns a generated host thunk when no KERNEL_DATA address exists.",
            "No missing export is silently replaced by a default return or zero address."
        ],
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sdk_root", type=Path)
    parser.add_argument("image_blob", type=Path)
    parser.add_argument("--expected-sha1", required=True)
    parser.add_argument("--json", type=Path)
    args = parser.parse_args(argv)
    try:
        result = audit_image_blob(
            args.image_blob.read_bytes(),
            args.expected_sha1,
            args.sdk_root,
        )
    except (OSError, AuditError, UnicodeDecodeError) as error:
        print(f"[HULK/USA-IMPORT-RECORDS] ERROR: {error}", file=sys.stderr)
        return 1
    print("[HULK/USA-IMPORT-RECORDS] " + json.dumps(result["counts"], sort_keys=True))
    for item in result["unresolved"]:
        print(
            "[HULK/USA-IMPORT-RECORDS] unresolved "
            f"{item['library']} {item['ordinal']} "
            f"function_records={item['function_records']} "
            f"variable_records={item['variable_records']}"
        )
    if args.json:
        args.json.parent.mkdir(parents=True, exist_ok=True)
        args.json.write_text(json.dumps(result, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
