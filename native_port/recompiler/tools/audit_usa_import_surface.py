#!/usr/bin/env python3
"""Inventory USA function imports against source-declared pinned SDK exports.

The import table is the exact generated PPCImports[] emitted by XEXRecomp.
Export discovery scans the runtime source tree for KERNEL_EXPORT/XAM_EXPORT/
XBDM_EXPORT registrations. This is a source-level cross-reference; actual
runtime resolution remains the authority because compile-time conditionals
may affect which declarations are present in a particular target.
"""
from __future__ import annotations
import argparse
from collections import defaultdict
import json
from pathlib import Path
import re
import sys

IMPORT_TABLE = re.compile(
    r"\bconst\s+PPCImport\s+PPCImports\s*\[\s*\]\s*=\s*\{(?P<body>.*?)\};",
    re.DOTALL,
)
IMPORT_ROW = re.compile(
    r'\{\s*"(?P<library>[^"]+)"\s*,\s*(?P<ordinal>0[xX][0-9A-Fa-f]+|[0-9]+)\s*\}'
)
EXPORT = re.compile(
    r"\b(?P<macro>KERNEL_EXPORT|XAM_EXPORT|XBDM_EXPORT)\s*"
    r"\(\s*(?P<ordinal>0[xX][0-9A-Fa-f]+|[0-9]+)\s*,\s*(?P<name>[A-Za-z_][A-Za-z0-9_]*)\s*\)"
)
LIBRARIES = {
    "xboxkrnl.exe": "KERNEL_EXPORT",
    "xam.xex": "XAM_EXPORT",
    "xbdm.xex": "XBDM_EXPORT",
}

def strip_cpp_comments(source: str) -> str:
    """Remove comments while preserving string literals and line boundaries."""
    token = re.compile(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*.*?\*/', re.DOTALL)
    out = []
    pos = 0
    for match in token.finditer(source):
        out.append(source[pos:match.start()])
        text = match.group(0)
        if text.startswith('"'):
            out.append(text)
        else:
            out.append("\n" * text.count("\n"))
        pos = match.end()
    out.append(source[pos:])
    return "".join(out)

def parse_imports(mapping_text: str) -> list[dict]:
    matches = list(IMPORT_TABLE.finditer(mapping_text))
    if len(matches) != 1:
        raise ValueError(f"expected exactly one generated PPCImports[] table, found {len(matches)}")
    rows = []
    for item in IMPORT_ROW.finditer(matches[0].group("body")):
        rows.append({
            "library": item.group("library").strip(),
            "ordinal": int(item.group("ordinal"), 0),
        })
    if not rows:
        raise ValueError("generated PPCImports[] table contains no function-import rows")
    return rows

def collect_exports(sdk_root: Path) -> dict[tuple[str, int], list[dict]]:
    runtime = sdk_root / "runtime"
    if not runtime.is_dir():
        raise ValueError(f"pinned SDK runtime directory not found: {runtime}")
    exports: dict[tuple[str, int], list[dict]] = defaultdict(list)
    macro_to_library = {macro: library for library, macro in LIBRARIES.items()}
    for path in sorted(runtime.rglob("*.cpp")):
        try:
            source = strip_cpp_comments(path.read_text(encoding="utf-8"))
        except UnicodeDecodeError as error:
            raise ValueError(f"non-UTF-8 SDK source: {path}") from error
        for match in EXPORT.finditer(source):
            library = macro_to_library[match.group("macro")]
            ordinal = int(match.group("ordinal"), 0)
            exports[(library, ordinal)].append({
                "name": match.group("name"),
                "source": path.relative_to(sdk_root).as_posix(),
            })
    return exports

def audit_import_surface(sdk_root: Path, mapping_path: Path) -> dict:
    if not mapping_path.is_file():
        raise ValueError(f"generated PPC mapping not found: {mapping_path}")
    imports = parse_imports(mapping_path.read_text(encoding="utf-8"))
    exports = collect_exports(sdk_root)
    missing = []
    resolved = []
    for index, item in enumerate(imports):
        library = item["library"].casefold()
        ordinal = item["ordinal"]
        definitions = exports.get((library, ordinal), [])
        row = {
            "slot": index,
            "library": item["library"],
            "ordinal": ordinal,
            "ordinal_hex": f"0x{ordinal:X}",
        }
        if definitions:
            row["source_declarations"] = definitions
            resolved.append(row)
        else:
            missing.append(row)
    duplicates = []
    for (library, ordinal), definitions in sorted(exports.items()):
        if len(definitions) > 1:
            duplicates.append({
                "library": library,
                "ordinal": ordinal,
                "ordinal_hex": f"0x{ordinal:X}",
                "source_declarations": definitions,
            })
    return {
        "schema": 1,
        "classification": "source-declared HLE export inventory; runtime dispatch remains authoritative",
        "mapping": mapping_path.name,
        "imports_total": len(imports),
        "imports_with_source_export": len(resolved),
        "imports_without_source_export": len(missing),
        "duplicate_export_keys": len(duplicates),
        "missing": missing,
        "duplicate_exports": duplicates,
    }

def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("sdk_root", type=Path)
    parser.add_argument("mapping_cpp", type=Path)
    parser.add_argument("--json", type=Path)
    parser.add_argument("--require-zero", action="store_true",
                        help="fail if source-level missing or duplicate export pairs remain")
    args = parser.parse_args(argv)
    try:
        report = audit_import_surface(args.sdk_root, args.mapping_cpp)
    except (OSError, ValueError) as error:
        print(f"[HULK/USA-IMPORT-AUDIT] ERROR: {error}", file=sys.stderr)
        return 2
    print("[HULK/USA-IMPORT-AUDIT] "
          f"total={report['imports_total']} with_source_export={report['imports_with_source_export']} "
          f"without_source_export={report['imports_without_source_export']} "
          f"duplicate_export_keys={report['duplicate_export_keys']}")
    for item in report["missing"]:
        print("[HULK/USA-IMPORT-AUDIT] missing "
              f"library={item['library']} ordinal={item['ordinal_hex']} slot={item['slot']}")
    for item in report["duplicate_exports"]:
        sources = ",".join(x["source"] for x in item["source_declarations"])
        print("[HULK/USA-IMPORT-AUDIT] duplicate "
              f"library={item['library']} ordinal={item['ordinal_hex']} sources={sources}")
    if args.json:
        args.json.parent.mkdir(parents=True, exist_ok=True)
        args.json.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n",
                             encoding="utf-8", newline="\n")
    if args.require_zero and (report["imports_without_source_export"] or report["duplicate_export_keys"]):
        return 1
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
