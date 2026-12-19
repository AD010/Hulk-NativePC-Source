#!/usr/bin/env python3
"""Verify the actual USA XEX codegen retains the first-start XEX kernel import thunk."""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
GENERATED = ROOT / "generated" / "game"
THUNK = 0x821A03F0
ORDINAL = 0x012B
LIBRARY = "xboxkrnl.exe"
XIDATA_THUNK = 0x8211FD30
XIDATA_TARGET = 0x821BA5C0


def fail(message: str) -> int:
    print(f"[HULK/XEX-IMPORT-CODEGEN] FAIL: {message}", file=sys.stderr)
    return 1


def main() -> int:
    mapping_path = GENERATED / "ppc_func_mapping.cpp"
    if not mapping_path.is_file():
        return fail(f"missing generated mapping: {mapping_path}")
    source = mapping_path.read_text(encoding="utf-8", errors="strict")
    thunk_name = f"{THUNK:08X}"
    mapping = re.findall(
        rf"\{{\s*0x{thunk_name}u\s*,\s*sub_{thunk_name}\s*,\s*__imp__sub_{thunk_name}\s*\}}",
        source,
    )
    if len(mapping) != 1:
        return fail(f"expected one generated PPC mapping for 0x{THUNK:08X}, found {len(mapping)}")

    imports_match = re.search(
        r"const\s+PPCImport\s+PPCImports\[\]\s*=\s*\{(.*?)\{\s*nullptr\s*,\s*0\s*\}",
        source,
        re.S,
    )
    if not imports_match:
        return fail("PPCImports array or terminator is missing")
    import_rows = re.findall(
        r'\{\s*"([^"]+)"\s*,\s*(\d+)\s*\}',
        imports_match.group(1),
    )
    matches = [(lib, int(ordinal)) for lib, ordinal in import_rows
               if lib == LIBRARY and int(ordinal) == ORDINAL]
    if not matches:
        return fail(f"PPCImports does not bind {LIBRARY} ordinal 0x{ORDINAL:04X}")

    # The signed ADDI in 0x8211FD30 resolves to 0x821BA5C0 (a standalone blr).
    # Both the executable .xidata thunk and that original PPC leaf must dispatch.
    for address, label in ((XIDATA_THUNK, "USA .xidata thunk"),
                           (XIDATA_TARGET, "USA .xidata destination")):
        name = f"{address:08X}"
        rows = re.findall(
            rf"\{{\s*0x{name}u\s*,\s*sub_{name}\s*,\s*__imp__sub_{name}\s*\}}",
            source,
        )
        if len(rows) != 1:
            return fail(f"expected one generated mapping for {label} 0x{address:08X}, found {len(rows)}")

    print(
        f"[HULK/XEX-IMPORT-CODEGEN] PASS: import 0x{THUNK:08X} -> "
        f"{LIBRARY}!0x{ORDINAL:04X}; .xidata 0x{XIDATA_THUNK:08X} -> "
        f"0x{XIDATA_TARGET:08X}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
