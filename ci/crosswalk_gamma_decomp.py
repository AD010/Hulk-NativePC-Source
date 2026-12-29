#!/usr/bin/env python3
"""Crosswalk NativePC/recompiler address sets against the GAMMA function index.

Metadata-only analysis. Classifies exact function entries, interior addresses,
and absent addresses, and follows GAMMA jump-stub labels as unverified leads.
Never executes guest code or edits codegen TOMLs. Because GAMMA's source XEX
hash differs from the pinned NativePC USA XEX, every crosswalk result remains
a hypothesis until the target instruction and ABI are checked on the USA image.
"""
from __future__ import annotations

import argparse
import bisect
import collections
import json
from pathlib import Path
import re
import sys
import tomllib
from typing import Iterable, Mapping

from import_gamma_decomp_archive import (
    EXPECTED_SHA256,
    GAME_CATEGORIES,
    ImportError,
    load_archive,
)

FORMAT = "hulk-gamma-address-crosswalk-v1"
_DEFINE_RE = re.compile(
    r"^\s*#\s*define\s+(HULK_XEX_[A-Za-z0-9_]+)\s+UINT32_C\(\s*(0x[0-9A-Fa-f]+)\s*\)",
    re.MULTILINE,
)


def address_value(value: object) -> int:
    if isinstance(value, bool):
        raise ValueError(f"Invalid address value: {value!r}")
    if isinstance(value, int):
        address = value
    elif isinstance(value, str):
        text = value.strip()
        if not text:
            raise ValueError("Empty address value")
        address = int(text, 16)
    else:
        raise ValueError(f"Invalid address value: {value!r}")
    if not 0 <= address <= 0xFFFFFFFF:
        raise ValueError(f"Address outside 32-bit range: {address!r}")
    return address


def _public_entry(record: dict) -> dict:
    return {
        "function": record["function"],
        "ppc_address": record["ppc_address"],
        "size_bytes": record["size_bytes"],
        "status": record["status"],
        "category": record["category"],
        "names": list(record.get("names", [])),
        "source_file": record.get("source_file", ""),
        "draft_similarity_percent": record.get("draft_similarity_percent", ""),
        "jump_target": record.get("jump_target"),
    }


class FunctionIndex:
    """Half-open interval index over disjoint GAMMA function records."""

    def __init__(self, records: Iterable[dict]):
        self._records = sorted(records, key=lambda row: int(row["ppc_address"], 16))
        self._by_address: dict[int, dict] = {}
        self._starts: list[int] = []
        previous_end = -1
        for record in self._records:
            start = int(record["ppc_address"], 16)
            size = int(record["size_bytes"])
            if size <= 0 or start < previous_end:
                raise ValueError(
                    f"Overlapping or non-positive function interval: {record['ppc_address']}"
                )
            previous_end = start + size
            self._by_address[start] = record
            self._starts.append(start)

    def locate(self, address: int) -> dict:
        address = address_value(address)
        record = self._by_address.get(address)
        if record is not None:
            return {"kind": "exact", "entry": _public_entry(record)}
        index = bisect.bisect_right(self._starts, address) - 1
        if index >= 0:
            enclosing = self._records[index]
            start = int(enclosing["ppc_address"], 16)
            if address < start + int(enclosing["size_bytes"]):
                return {
                    "kind": "interior",
                    "offset_bytes": address - start,
                    "enclosing": _public_entry(enclosing),
                }
        return {"kind": "absent"}

    def resolve_stub(self, address: int, max_hops: int = 32) -> dict:
        if max_hops < 0:
            raise ValueError("max_hops must be non-negative")
        address = address_value(address)
        initial = self.locate(address)
        if initial["kind"] != "exact" or initial["entry"]["category"] != "jump_stub":
            if initial["kind"] == "exact":
                return {
                    "outcome": "terminal_function", "hops": 0,
                    "terminal": initial["entry"], "initial": initial,
                }
            return {
                "outcome": f"initial_{initial['kind']}", "hops": 0,
                "terminal": None, "initial": initial,
            }

        seen: set[int] = set()
        current = address
        hops = 0
        while True:
            if current in seen:
                return {
                    "outcome": "cycle", "hops": hops,
                    "cycle_address": f"0x{current:08X}",
                    "terminal": None, "initial": initial,
                }
            seen.add(current)
            location = self.locate(current)
            if location["kind"] != "exact":
                outcome = "interior_target" if location["kind"] == "interior" else "absent_target"
                return {
                    "outcome": outcome, "hops": hops, "terminal": None,
                    "target_location": location, "initial": initial,
                }
            entry = location["entry"]
            if entry["category"] != "jump_stub":
                return {
                    "outcome": "terminal_function", "hops": hops,
                    "terminal": entry, "initial": initial,
                }
            target = entry.get("jump_target")
            if not target:
                return {
                    "outcome": "unresolved_stub_target", "hops": hops,
                    "terminal": None, "initial": initial,
                }
            if hops >= max_hops:
                return {
                    "outcome": "max_hops_exceeded", "hops": hops,
                    "terminal": None, "initial": initial,
                }
            current = address_value(target)
            hops += 1


def load_repository_sets(root: Path) -> dict[str, dict[str, int]]:
    """Load current NativePC symbols, bridge constants, and two codegen lists."""
    root = root.resolve()
    sets: dict[str, dict[str, int]] = {}

    game = tomllib.loads(
        (root / "native_port/recompiler/config/game.toml").read_text(encoding="utf-8")
    )
    symbols = game.get("symbols", {})
    if not isinstance(symbols, dict):
        raise ValueError("game.toml [symbols] must be a table")
    sets["game_toml_symbols"] = {
        str(label): address_value(value) for label, value in sorted(symbols.items())
    }

    api_header = (root / "native_port/src/xex_guest_runtime_api.h").read_text(encoding="utf-8")
    sets["xex_bridge_constants"] = {
        label: int(hex_text, 16)
        for label, hex_text in sorted(_DEFINE_RE.findall(api_header))
    }

    for filename, name in (
        ("missing_funcs.toml", "missing_funcs_toml"),
        ("indirect_funcs.toml", "indirect_funcs_toml"),
    ):
        document = tomllib.loads(
            (root / "native_port" / filename).read_text(encoding="utf-8")
        )
        functions = document.get("functions", {})
        if not isinstance(functions, dict):
            raise ValueError(f"{filename} [functions] must be a table")
        sets[name] = {
            str(label): address_value(label)
            for label in sorted(functions, key=lambda key: address_value(key))
        }
    return sets


def crosswalk_records(
    records: list[dict],
    sets: Mapping[str, Mapping[str, int] | Iterable[int]],
    source: dict | None = None,
) -> dict:
    index = FunctionIndex(records)
    normalized: dict[str, dict[int, list[str]]] = {}
    all_addresses: set[int] = set()

    for name, values in sets.items():
        if isinstance(values, Mapping):
            labels_by_address: dict[int, list[str]] = collections.defaultdict(list)
            for address, label in sorted(
                ((address_value(value), str(label)) for label, value in values.items()),
                key=lambda pair: (pair[0], pair[1]),
            ):
                if label not in labels_by_address[address]:
                    labels_by_address[address].append(label)
            normalized[name] = dict(sorted(labels_by_address.items()))
        else:
            normalized[name] = {address: [] for address in sorted({address_value(v) for v in values})}
        all_addresses.update(normalized[name])

    locations = {}
    for address in sorted(all_addresses):
        key = f"0x{address:08X}"
        location = index.locate(address)
        locations[key] = {
            "address": key,
            "location": location,
            "stub_resolution": index.resolve_stub(address),
        }

    reports = {}
    for name, address_labels in normalized.items():
        location_counts = collections.Counter()
        exact_categories = collections.Counter()
        interior_categories = collections.Counter()
        resolution_counts = collections.Counter()
        terminal_game: set[int] = set()
        terminal_open: set[int] = set()
        input_exact_game: set[int] = set()
        max_hops = 0

        for address in address_labels:
            item = locations[f"0x{address:08X}"]
            location = item["location"]
            resolution = item["stub_resolution"]
            location_counts[location["kind"]] += 1
            if location["kind"] == "exact":
                category = location["entry"]["category"]
                exact_categories[category] += 1
                if category in GAME_CATEGORIES:
                    input_exact_game.add(address)
            elif location["kind"] == "interior":
                interior_categories[location["enclosing"]["category"]] += 1
            resolution_counts[resolution["outcome"]] += 1
            max_hops = max(max_hops, int(resolution["hops"]))
            terminal = resolution.get("terminal")
            if terminal and terminal["category"] in GAME_CATEGORIES:
                target = int(terminal["ppc_address"], 16)
                terminal_game.add(target)
                if terminal["category"] in ("draft", "open"):
                    terminal_open.add(target)

        reports[name] = {
            "address_count": len(address_labels),
            "location_kind_counts": dict(sorted(location_counts.items())),
            "exact_category_counts": dict(sorted(exact_categories.items())),
            "interior_enclosing_category_counts": dict(sorted(interior_categories.items())),
            "resolution_outcome_counts": dict(sorted(resolution_counts.items())),
            "input_exact_game_function_count": len(input_exact_game),
            "unique_terminal_game_targets": len(terminal_game),
            "terminal_draft_or_open_targets": len(terminal_open),
            "new_terminal_game_targets": len(terminal_game - input_exact_game),
            "max_stub_hops": max_hops,
            "addresses": [f"0x{address:08X}" for address in address_labels],
            "labels_by_address": {
                f"0x{address:08X}": labels
                for address, labels in address_labels.items() if labels
            },
        }

    return {
        "format": FORMAT,
        "source": source or {},
        "policy": {
            "auto_edits_codegen_lists": False,
            "note": (
                "Jump-stub classification and resolved targets are GAMMA metadata leads. "
                "Verify target instructions and ABI on NativePC's pinned USA XEX before "
                "changing missing_funcs.toml or indirect_funcs.toml. open/draft are C++ "
                "matching states, not static-recompilation exclusions."
            ),
        },
        "locations": locations,
        "sets": reports,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path, help="SHA-pinned Project GAMMA metadata ZIP")
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--expected-sha256", default=EXPECTED_SHA256)
    parser.add_argument("--json-out", type=Path)
    parser.add_argument("--replace", action="store_true")
    parser.add_argument("--address", action="append", default=[])
    args = parser.parse_args(argv)

    try:
        archive = load_archive(args.archive, args.expected_sha256)
        sets = load_repository_sets(args.root)
        if args.address:
            extra = [address_value(value) for value in args.address]
            sets["cli_extra_addresses"] = {f"0x{value:08X}": value for value in extra}
        report = crosswalk_records(
            archive["functions"], sets,
            source={**archive["source"], "summary": archive["summary"]},
        )
        if args.json_out:
            output = args.json_out.expanduser().resolve()
            if output == args.archive.expanduser().resolve():
                raise ImportError("Output path must not overwrite the source archive")
            if output.exists() and not args.replace:
                raise FileExistsError(f"{output} exists; pass --replace")
            output.parent.mkdir(parents=True, exist_ok=True)
            output.write_text(
                json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
            )
            print(f"json_out={output}")

        summary = {
            "format": report["format"],
            "sets": {
                name: {
                    key: value for key, value in data.items()
                    if key not in ("addresses", "labels_by_address")
                }
                for name, data in report["sets"].items()
            },
        }
        print(json.dumps(summary, indent=2, sort_keys=True))
        return 0
    except (OSError, ValueError, ImportError, tomllib.TOMLDecodeError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
