#!/usr/bin/env python3
"""Require logged USA guest thread start routines to exist in generated PPC dispatch."""
from __future__ import annotations

import re
import sys
from pathlib import Path

EXPECTED = {
    0x828AD018: "thread system routine from the supplied startup log",
    0x826CD498: "guest start routine from guest thread 0x14",
    0x8289E728: "guest start routine from guest thread 0x1C",
}

TABLE = re.compile(
    r"const\\s+PPCFuncMapping\\s+PPCFuncMappings\\[\\]\\s*=\\s*\\{(.*?)"
    r"^\\s*\\{0\\s*,\\s*nullptr\\s*\\},",
    re.MULTILINE | re.DOTALL,
)
ROW = re.compile(
    r"\\{\\s*0x([0-9a-fA-F]{8})u\\s*,\\s*([A-Za-z_]\\w*)"
    r"\\s*,\\s*__imp__([A-Za-z_]\\w*)\\s*\\}"
)
CODE_BASE = re.compile(r"const\\s+uint32_t\\s+PPCCodeBase\\s*=\\s*0x([0-9a-fA-F]+)u")
CODE_END = re.compile(r"const\\s+uint32_t\\s+PPCCodeEnd\\s*=\\s*0x([0-9a-fA-F]+)u")


def fail(message: str) -> int:
    print(f"[HULK/USA-THREAD-ENTRY] FAIL: {message}", file=sys.stderr)
    return 1


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: audit_usa_guest_thread_entries.py ppc_func_mapping.cpp", file=sys.stderr)
        return 2
    path = Path(sys.argv[1])
    if not path.is_file():
        return fail(f"generated mapping not found: {path}")

    source = path.read_text(encoding="utf-8-sig")
    table = TABLE.search(source)
    if not table:
        return fail("PPCFuncMappings table or its null terminator is missing")

    base = CODE_BASE.search(source)
    end = CODE_END.search(source)
    if not base or not end:
        return fail("PPCCodeBase/PPCCodeEnd are missing")
    code_base, code_end = int(base.group(1), 16), int(end.group(1), 16)
    if code_base >= code_end:
        return fail(f"invalid generated PPC code range 0x{code_base:08X}..0x{code_end:08X}")

    rows: dict[int, list[tuple[str, str]]] = {}
    for match in ROW.finditer(table.group(1)):
        address = int(match.group(1), 16)
        rows.setdefault(address, []).append((match.group(2), match.group(3)))

    errors = []
    for address, description in EXPECTED.items():
        entries = rows.get(address, [])
        if not code_base <= address < code_end:
            errors.append(f"0x{address:08X} ({description}) is outside generated code range")
            continue
        if len(entries) != 1:
            errors.append(f"0x{address:08X} ({description}) has {len(entries)} mapping entries")
            continue
        symbol, implementation = entries[0]
        if symbol != implementation:
            errors.append(
                f"0x{address:08X} maps {symbol}, but dispatch points to __imp__{implementation}"
            )
    if errors:
        return fail("; ".join(errors))

    print(
        "[HULK/USA-THREAD-ENTRY] PASS: system trampoline 0x828AD018 and guest callbacks "
        "0x826CD498/0x8289E728 are each present once in PPCFuncMappings"
    )
    print(f"[HULK/USA-THREAD-ENTRY] generated PPC range 0x{code_base:08X}..0x{code_end:08X}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
