#!/usr/bin/env python3
"""Generate USA class metadata from the decompressed XEX guest-address basefile.

XEX Basic blocks are already laid out at LoadAddress. Guest bytes are read at
basefile[guest_VA - LoadAddress]. PE raw pointers remain metadata only.
"""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
import re
import struct
import zlib
from pathlib import Path

from hulk_xex_basefile_image import XEXBasefileError, XEXBasefileImage

BASE = 0x82000000
SHA = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
# USA EStorable class-registration callee, verified from CP401 basefile.
# 0x826CEFC0 is the name-character predicate, not the class registrar.
TARGET = 0x826C35C0
REGISTER_CLASS_PROLOGUE = 0x7D8802A6  # mflr r12
REGISTER_CLASS_END = 0x826C3638       # exact .pdata end, exclusive
EXPECTED_PDATA_FUNCTIONS = 31053
COUNT = 715
EXPECTED_SIZE_OF_IMAGE = 0x0140E200
EXPECTED_SECTIONS = {
    ".text": (0xBAF523, 0x1B2000, 0xBAF600, 0x1A6600),
    ".rdata": (0xC12DA, 0x400, 0xC1400, 0x400),
    ".xidata": (0xA1FC8, 0x110000, 0xA2000, 0x104600),
    ".data": (0x2E5F9C, 0xE10000, 0x3DC00, 0xDFE000),
}


def sign_extend_16(value: int) -> int:
    return (value ^ 0x8000) - 0x8000


def branch_link_target(word: int, pc: int) -> int | None:
    if word >> 26 != 18 or not (word & 1):
        return None
    displacement = word & 0x03FFFFFC
    if displacement & 0x02000000:
        displacement -= 0x04000000
    return (displacement if word & 2 else pc + displacement) & 0xFFFFFFFF


class XexBasefile:
    """Pinned USA XEX guest-memory view; section raw offsets are never read."""

    def __init__(
        self,
        data: bytes,
        *,
        expected_sha256: str = SHA,
        expected_base: int = BASE,
        enforce_usa_geometry: bool = True,
    ) -> None:
        self.image = XEXBasefileImage.parse(
            data,
            expected_sha256=expected_sha256,
            expected_base=expected_base,
            expected_machine=0x01F2,
        )
        self.data = self.image.data
        self.base = self.image.image_base
        self.sections = {section.name: section for section in self.image.sections}
        if enforce_usa_geometry:
            if self.image.size_of_image != EXPECTED_SIZE_OF_IMAGE:
                raise ValueError("USA XEX SizeOfImage mismatch")
            for name, expected in EXPECTED_SECTIONS.items():
                section = self.section(name)
                actual = (
                    section.virtual_size,
                    section.virtual_address,
                    section.raw_size,
                    section.raw_pointer,
                )
                if actual != expected:
                    raise ValueError(f"USA XEX section geometry changed: {name}={actual}")

    def section(self, name: str):
        section = self.sections.get(name)
        if section is None:
            raise ValueError(f"USA XEX section is missing: {name}")
        return section

    def virtual_range(self, va: int, size: int = 1, expected: str | None = None):
        if size <= 0:
            raise ValueError("guest virtual range must be non-empty")
        section = self.image.section_at(va, size)
        if section is None:
            raise ValueError(f"VA 0x{va:08X} outside one XEX virtual section")
        if expected is not None and section.name != expected:
            raise ValueError(f"VA 0x{va:08X} is in {section.name}, expected {expected}")
        return section

    def offset(self, va: int, size: int = 1, expected: str | None = None):
        section = self.virtual_range(va, size, expected)
        return self.image.basefile_offset(va, size), section

    def read(self, va: int, size: int, expected: str | None = None) -> bytes:
        self.virtual_range(va, size, expected)
        return self.image.read_va(va, size)

    def u32(self, va: int, expected: str | None = None) -> int:
        return struct.unpack(">I", self.read(va, 4, expected))[0]

    def cstr(self, va: int, expected: str) -> str:
        section = self.virtual_range(va, 1, expected)
        end_rva = section.virtual_address + section.virtual_extent
        available = end_rva - (va - self.base)
        raw = self.read(va, min(256, available), expected)
        terminator = raw.find(b"\0")
        if terminator < 0:
            raise ValueError(f"unterminated class name at 0x{va:08X}")
        value = raw[:terminator].decode("ascii")
        if not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_:]*", value):
            raise ValueError(f"invalid class name at 0x{va:08X}")
        return value


def setup_registers(pe: XexBasefile, pc: int) -> dict[int, int | None]:
    sequence: list[int] = []
    for distance in range(4, 161, 4):
        word = pe.u32(pc - distance, ".text")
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


def verify_registration_target(
    pe: XexBasefile,
    factory_target: int = TARGET,
    *,
    expected_pdata_count: int = EXPECTED_PDATA_FUNCTIONS,
) -> tuple[int, int, int]:
    """Authenticate the registrar entry against its PPC prologue and PData owner.

    All reads use CP401's decompressed-XEX guest addressing:
    basefile[guest_VA - LoadAddress]. PE PointerToRawData is never applied
    as a second mapping.
    """
    prologue = pe.u32(factory_target, ".text")
    if prologue != REGISTER_CLASS_PROLOGUE:
        raise ValueError(
            f"class registration prologue mismatch at 0x{factory_target:08X}: "
            f"0x{prologue:08X}"
        )

    section = pe.section(".pdata")
    pdata_va = pe.base + section.virtual_address
    pdata = pe.read(pdata_va, section.virtual_extent, ".pdata")
    if not pdata or len(pdata) % 8:
        raise ValueError("USA .pdata extent is not a non-empty array of 8-byte records")

    record_count = 0
    owner: tuple[int, int, int] | None = None
    terminator = False
    for offset in range(0, len(pdata), 8):
        start, packed = struct.unpack_from(">II", pdata, offset)
        if start == 0 and packed == 0:
            if any(pdata[offset:]):
                raise ValueError("non-zero bytes after USA .pdata terminator")
            terminator = True
            break
        words = (packed >> 8) & 0x003FFFFF
        prologue_words = packed & 0xFF
        end = start + words * 4
        if (
            not start or not words or prologue_words > words
            or (start & 3) or end > 0x100000000
        ):
            raise ValueError(f"invalid USA .pdata record at guest offset 0x{offset:X}")
        record_count += 1
        if start <= factory_target < end:
            if owner is not None:
                raise ValueError(
                    f"overlapping USA .pdata owners for 0x{factory_target:08X}"
                )
            owner = (start, end, prologue_words)

    if not terminator:
        raise ValueError("USA .pdata terminator is missing")
    if record_count != expected_pdata_count:
        raise ValueError(
            f"USA .pdata function count {record_count} != {expected_pdata_count}"
        )
    if owner is None or owner[0] != factory_target:
        raise ValueError(
            f"class registrar 0x{factory_target:08X} is not a PData function entry"
        )
    if factory_target == TARGET and owner != (
        TARGET, REGISTER_CLASS_END, 3
    ):
        raise ValueError(
            "pinned USA class registrar PData interval/prologue changed: "
            + repr(owner)
        )
    return owner


def scan(pe: XexBasefile, factory_target: int = TARGET) -> list[dict]:
    text = pe.section(".text")
    start = pe.base + text.virtual_address
    code = pe.read(start, text.virtual_extent, ".text")
    rows = []
    target_counts: Counter[int] = Counter()
    target_sites: dict[int, list[int]] = defaultdict(list)
    direct_bl_count = 0
    for offset in range(0, len(code) - 3, 4):
        pc = start + offset
        word = struct.unpack_from(">I", code, offset)[0]
        target = branch_link_target(word, pc)
        if target is None:
            continue
        direct_bl_count += 1
        target_counts[target] += 1
        if len(target_sites[target]) < 3:
            target_sites[target].append(pc)
        if target != factory_target:
            continue
        values = [setup_registers(pe, pc).get(register) for register in range(3, 10)]
        if any(value is None for value in values):
            raise ValueError(f"unresolved factory ABI at 0x{pc:08X}")
        meta, callback0, callback1, callback2, flags, name_va, parent = map(int, values)
        name = pe.cstr(name_va, ".rdata")
        rows.append({
            "call": pc, "meta": meta,
            "cbs": (callback0, callback1, callback2),
            "flags": flags, "nameva": name_va,
            "crc": zlib.crc32(name.encode("ascii")) & 0xFFFFFFFF,
            "parent": parent, "name": name,
        })
    if not rows:
        top = sorted(target_counts.items(), key=lambda item: (-item[1], item[0]))[:12]
        summary = "; ".join(
            f"0x{target:08X}:{count}@"
            + ",".join(f"0x{site:08X}" for site in target_sites[target])
            for target, count in top
        )
        section_detail = (
            f"VA=0x{start:08X}, virtual_extent=0x{text.virtual_extent:X}, "
            f"raw_size=0x{text.raw_size:X}, raw_pointer=0x{text.raw_pointer:X}"
        )
        print(
            "[CLASS-CATALOG-DIAG] "
            f"direct_bl={direct_bl_count}; factory_target=0x{factory_target:08X}; "
            f"factory_target_calls={target_counts[factory_target]}; {section_detail}; "
            f"top_targets={summary or 'none'}"
        )
    return rows


def validate(pe: XexBasefile, rows: list[dict]) -> None:
    if len(rows) != COUNT:
        raise ValueError(f"USA class registration count {len(rows)} != {COUNT}")
    names: set[str] = set()
    metas: set[int] = set()
    hashes: set[int] = set()
    calls: set[int] = set()
    by_meta: dict[int, dict] = {}
    for row in rows:
        pe.offset(row["call"], 4, ".text")
        pe.offset(row["nameva"], 1, ".rdata")
        if (row["meta"] | row["parent"]) & 3:
            raise ValueError("class meta/parent not aligned in virtual .data")
        pe.virtual_range(row["meta"], 4, ".data")
        pe.virtual_range(row["parent"], 4, ".data")
        if (
            row["name"] in names or row["meta"] in metas
            or row["crc"] in hashes or row["call"] in calls
        ):
            raise ValueError("duplicate class identity")
        if not 0 <= row["flags"] <= 0xFFFF:
            raise ValueError("registration word overflow")
        for callback in row["cbs"]:
            if callback & 3:
                raise ValueError(f"unaligned PPC callback token 0x{callback:08X}")
            if pe.virtual_range(callback, 1).name not in (".xidata", ".text"):
                raise ValueError(f"bad PPC callback token 0x{callback:08X}")
        names.add(row["name"])
        metas.add(row["meta"])
        hashes.add(row["crc"])
        calls.add(row["call"])
        by_meta[row["meta"]] = row

    roots = [row for row in rows if row["meta"] == row["parent"]]
    if len(roots) != 1 or roots[0]["name"] != "EStorable":
        raise ValueError("expected one EStorable root")
    for row in rows:
        if row["parent"] not in by_meta:
            raise ValueError("unresolved parent")
        current = row
        seen: set[int] = set()
        while current["meta"] != current["parent"]:
            if current["meta"] in seen:
                raise ValueError("class parent cycle")
            seen.add(current["meta"])
            current = by_meta[current["parent"]]
            if len(seen) > len(rows):
                raise ValueError("parent traversal overflow")


def render(rows: list[dict]) -> str:
    output = []
    for row in rows:
        callback0, callback1, callback2 = row["cbs"]
        output.append(
            f'    {{0x{row["call"]:08X}u, 0x{row["meta"]:08X}u, '
            f'{{0x{callback0:08X}u, 0x{callback1:08X}u, 0x{callback2:08X}u}}, '
            f'{row["flags"]}u, 0x{row["nameva"]:08X}u, 0x{row["crc"]:08X}u, '
            f'0x{row["parent"]:08X}u, "{row["name"]}"}},'
        )
    return "\n".join(output) + "\n"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xex-basefile", type=Path, required=True)
    parser.add_argument("--factory-target", type=lambda value: int(value, 0), default=TARGET)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args(argv)
    try:
        image = XexBasefile(args.xex_basefile.read_bytes())
        verify_registration_target(image, args.factory_target)
        rows = scan(image, factory_target=args.factory_target)
        validate(image, rows)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(render(rows), encoding="utf-8", newline="\n")
        print(
            f"PASS: {len(rows)} USA registrations at factory 0x{args.factory_target:08X}; EStorable root; "
            "parent graph closed; XEX guest-RVA reads verified"
        )
        return 0
    except (OSError, ValueError, UnicodeError, XEXBasefileError) as error:
        print(f"FAIL: {error}")
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
