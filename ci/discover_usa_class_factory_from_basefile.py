#!/usr/bin/env python3
"""Discover USA class-factory call candidates in the authenticated XEX guest VA image.

This is a static structural scan only. It never assigns class semantics, ABIs,
or runtime ownership unless the complete registration argument tuple and its
source-section constraints are present at a PData-owned direct BL site.
"""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import re
import struct
import zlib

from generate_usa_native_class_catalog import (
    BASE,
    SHA,
    XexBasefile,
    branch_link_target,
    sign_extend_16,
)
from hulk_xex_basefile_image import XEXBasefileError

EXPECTED_PDATA = 31053
MAX_BACKTRACK = 160
MAX_NAME_BYTES = 256


def read_pdata(image: XexBasefile) -> list[tuple[int, int]]:
    section = image.section(".pdata")
    start = image.base + section.virtual_address
    raw = image.read(start, section.virtual_extent, ".pdata")
    rows: list[tuple[int, int]] = []
    terminator = False
    for at in range(0, len(raw), 8):
        begin, packed = struct.unpack_from(">II", raw, at)
        if begin == 0 and packed == 0:
            if any(raw[at:]):
                raise ValueError("non-zero bytes after PData terminator")
            terminator = True
            break
        words = (packed >> 8) & 0x003FFFFF
        prolog = packed & 0xFF
        end = begin + words * 4
        if not begin or not words or prolog > words or begin & 3 or end > 0x100000000:
            raise ValueError(f"invalid PData record at section offset 0x{at:X}")
        rows.append((begin, end))
    if len(rows) != EXPECTED_PDATA:
        raise ValueError(f"PData record count {len(rows)} != {EXPECTED_PDATA}")
    if not terminator:
        raise ValueError("PData terminator is absent")
    rows.sort()
    for first, second in zip(rows, rows[1:]):
        if second[0] < first[1]:
            raise ValueError("overlapping PData function ranges")
    return rows


def find_owner(rows: list[tuple[int, int]], address: int) -> tuple[int, int] | None:
    lo, hi = 0, len(rows)
    while lo < hi:
        mid = (lo + hi) // 2
        if rows[mid][0] <= address:
            lo = mid + 1
        else:
            hi = mid
    if lo:
        begin, end = rows[lo - 1]
        if begin <= address < end:
            return begin, end
    return None


def setup_registers(
    image: XexBasefile, pc: int, owner_start: int
) -> dict[int, int | None]:
    sequence: list[int] = []
    limit = min(MAX_BACKTRACK, pc - owner_start)
    for distance in range(4, limit + 1, 4):
        word = image.u32(pc - distance, ".text")
        opcode = word >> 26
        is_move = (
            (word & 0xFC0007FF) == 0x7C000378
            and ((word >> 21) & 31) == ((word >> 11) & 31)
        )
        if opcode not in (14, 15, 24) and not is_move:
            break
        sequence.append(word)

    registers: dict[int, int | None] = {}
    for word in reversed(sequence):
        opcode = word >> 26
        rd = (word >> 21) & 31
        ra = (word >> 16) & 31
        immediate = sign_extend_16(word & 0xFFFF)
        if opcode in (14, 15):
            old = 0 if ra == 0 else registers.get(ra)
            registers[rd] = (
                None if old is None
                else (old + (immediate << (16 if opcode == 15 else 0))) & 0xFFFFFFFF
            )
        elif opcode == 24:
            old = registers.get(rd)
            registers[ra] = None if old is None else old | (word & 0xFFFF)
        else:
            registers[ra] = registers.get(rd)
    return registers


def read_class_name(image: XexBasefile, address: int) -> str | None:
    try:
        section = image.virtual_range(address, 1, ".rdata")
        remaining = section.virtual_address + section.virtual_extent - (address - image.base)
        raw = image.read(address, min(MAX_NAME_BYTES, remaining), ".rdata")
    except ValueError:
        return None
    end = raw.find(b"\\0")
    if end <= 0:
        return None
    try:
        name = raw[:end].decode("ascii")
    except UnicodeDecodeError:
        return None
    return name if re.fullmatch(r"[A-Za-z_][A-Za-z0-9_:]*", name) else None


def section_ok(image: XexBasefile, address: int, section: str) -> bool:
    try:
        image.virtual_range(address, 4, section)
        return True
    except ValueError:
        return False


def structural_tuple(image: XexBasefile, values: list[int | None]) -> tuple[dict | None, str]:
    if any(value is None for value in values):
        return None, "unresolved_argument"
    meta, callback0, callback1, callback2, flags, name_va, parent = map(int, values)
    if meta & 3 or not section_ok(image, meta, ".data"):
        return None, "metadata_not_data"
    if parent & 3 or not section_ok(image, parent, ".data"):
        return None, "parent_not_data"
    if not 0 <= flags <= 0xFFFF:
        return None, "flags_out_of_range"
    name = read_class_name(image, name_va)
    if name is None:
        return None, "name_not_rdata_ascii"
    for callback in (callback0, callback1, callback2):
        if callback == 0:
            continue
        if callback & 3 or not (
            section_ok(image, callback, ".text")
            or section_ok(image, callback, ".xidata")
        ):
            return None, "callback_not_code_or_veneer"
    return ({
        "meta": f"0x{meta:08X}",
        "callbacks": [f"0x{callback0:08X}", f"0x{callback1:08X}", f"0x{callback2:08X}"],
        "flags": flags,
        "name_va": f"0x{name_va:08X}",
        "name": name,
        "name_crc32": f"0x{zlib.crc32(name.encode('ascii')) & 0xFFFFFFFF:08X}",
        "parent": f"0x{parent:08X}",
    }, "structurally_valid")


def discover(image: XexBasefile) -> dict:
    pdata = read_pdata(image)
    text = image.section(".text")
    text_start = image.base + text.virtual_address
    text_end = text_start + text.virtual_extent
    stats: dict[int, dict] = defaultdict(lambda: {
        "direct_bl": 0,
        "structurally_valid": 0,
        "rejected": Counter(),
        "rows": [],
    })
    for owner_start, owner_end in pdata:
        begin = max(owner_start, text_start)
        end = min(owner_end, text_end)
        for pc in range(begin, end - 3, 4):
            word = image.u32(pc, ".text")
            target = branch_link_target(word, pc)
            if target is None:
                continue
            row = stats[target]
            row["direct_bl"] += 1
            owner = find_owner(pdata, target)
            if owner is None or not section_ok(image, target, ".text"):
                row["rejected"]["target_not_pdata_text"] += 1
                continue
            regs = setup_registers(image, pc, owner_start)
            values = [regs.get(reg) for reg in range(3, 10)]
            candidate, status = structural_tuple(image, values)
            row["rejected"][status] += status != "structurally_valid"
            if candidate is None:
                continue
            candidate["call"] = f"0x{pc:08X}"
            candidate["call_pdata_owner"] = [f"0x{owner_start:08X}", f"0x{owner_end:08X}"]
            candidate["target_pdata_owner"] = [f"0x{owner[0]:08X}", f"0x{owner[1]:08X}"]
            row["rows"].append(candidate)
            row["structurally_valid"] += 1

    report_targets = []
    for target, row in sorted(
        stats.items(), key=lambda item: (-item[1]["structurally_valid"], -item[1]["direct_bl"], item[0])
    ):
        entries = row["rows"]
        metas = [item["meta"] for item in entries]
        names = [item["name"] for item in entries]
        parents = {item["parent"] for item in entries}
        roots = [
            item["name"] for item in entries
            if item["meta"] == item["parent"]
        ]
        unique = len(set(metas)) == len(metas) and len(set(names)) == len(names)
        closed = parents.issubset(set(metas))
        report_targets.append({
            "target": f"0x{target:08X}",
            "direct_bl": row["direct_bl"],
            "structurally_valid_calls": row["structurally_valid"],
            "unique_meta_and_name": unique,
            "parent_graph_closed": closed,
            "root_names": sorted(set(roots)),
            "rejections": dict(row["rejected"]),
            "rows": entries,
        })
    report_targets = [row for row in report_targets if row["structurally_valid_calls"]]
    report_targets.sort(key=lambda row: (
        -row["structurally_valid_calls"], -row["direct_bl"], row["target"]
    ))
    return {
        "format": "hulk-usa-class-factory-discovery-v1",
        "status": "STATIC_STRUCTURAL_CANDIDATES_ONLY",
        "source": {
            "basefile_sha256": SHA,
            "image_base": f"0x{BASE:08X}",
            "text_rva": f"0x{text.virtual_address:X}",
            "text_extent": f"0x{text.virtual_extent:X}",
            "pdata_functions": len(pdata),
        },
        "candidate_targets": report_targets,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xex-basefile", type=Path, required=True)
    parser.add_argument("--json-out", type=Path, required=True)
    args = parser.parse_args()
    try:
        image = XexBasefile(args.xex_basefile.read_bytes())
        result = discover(image)
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        args.json_out.write_text(
            json.dumps(result, indent=2, sort_keys=True) + "\\n",
            encoding="utf-8",
            newline="\\n",
        )
        for item in result["candidate_targets"][:30]:
            print(
                "[CLASS-FACTORY-CANDIDATE] "
                f"target={item['target']} direct_bl={item['direct_bl']} "
                f"valid={item['structurally_valid_calls']} unique={item['unique_meta_and_name']} "
                f"closed={item['parent_graph_closed']} roots={','.join(item['root_names'])}"
            )
        print(
            "[CLASS-FACTORY-DISCOVERY] "
            f"candidate_targets={len(result['candidate_targets'])} "
            f"status=STATIC_STRUCTURAL_CANDIDATES_ONLY"
        )
        return 0
    except (OSError, ValueError, XEXBasefileError) as error:
        print(f"[CLASS-FACTORY-DISCOVERY] FAIL: {error}")
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
