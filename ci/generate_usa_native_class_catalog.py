#!/usr/bin/env python3
"""Generate the USA class catalog from the decompressed XEX guest-memory basefile.

Guest code/data bytes are read at basefile[guest_VA - LoadAddress]. PE
PointerToRawData fields are validated as metadata only and are never applied
as a second mapping to the already laid-out XEX Basic basefile.
"""
from __future__ import annotations

import argparse
import hashlib
import re
import struct
import zlib
from pathlib import Path

from hulk_xex_basefile_image import XEXBasefileError, XEXBasefileImage

BASE = 0x82000000
SHA = "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
TARGET = 0x826CEFC0
COUNT = 715

EXPECTED_SECTIONS = {
    ".text": (0xBAF523, 0x1B2000, 0xBAF600, 0x1A6600),
    ".rdata": (0xC12DA, 0x400, 0xC1400, 0x400),
    ".xidata": (0xA1FC8, 0x110000, 0xA2000, 0x104600),
    ".data": (0x2E5F9C, 0xE10000, 0x3DC00, 0xDFE000),
}


def bl(word: int, pc: int) -> int | None:
    if word >> 26 != 18 or not (word & 1):
        return None
    displacement = word & 0x03FFFFFC
    if displacement & 0x02000000:
        displacement -= 0x04000000
    return (displacement if word & 2 else pc + displacement) & 0xFFFFFFFF


class XexBasefile:
    """Strict USA XEX guest-memory view; never a conventional PE raw-file view."""

    def __init__(
        self,
        data: bytes,
        *,
        expected_sha256: str = SHA,
        enforce_usa_geometry: bool = True,
    ) -> None:
        try:
            self.image = XEXBasefileImage.parse(
                data,
                expected_sha256=expected_sha256,
                expected_base=BASE,
                expected_machine=0x01F2,
            )
        except XEXBasefileError as error:
            raise ValueError(str(error)) from error
        self.data = self.image.data
        self.base = self.image.image_base
        self.sections = {section.name: section for section in self.image.sections}

        if enforce_usa_geometry:
            if self.image.size_of_image != 0x0140E200:
                raise ValueError("USA XEX PE SizeOfImage mismatch")
            for name, expected in EXPECTED_SECTIONS.items():
                section = self.sec_by_name(name)
                actual = (
                    section.virtual_size,
                    section.virtual_address,
                    section.raw_size,
                    section.raw_pointer,
                )
                if actual != expected:
                    raise ValueError(f"USA XEX section geometry changed: {name}={actual}")

    def sec_by_name(self, name: str):
        section = self.sections.get(name)
        if section is None:
            raise ValueError(f"USA XEX section is missing: {name}")
        return section

    def sec(self, va: int):
        section = self.image.section_at(va, 1)
        if section is None:
            raise ValueError(f"VA 0x{va:08X} outside USA XEX guest sections")
        return section

    def virtual_range(self, va: int, size: int = 1, expected: str | None = None):
        if size <= 0:
            raise ValueError("guest virtual range must be non-empty")
        section = self.image.section_at(va, size)
        if section is None:
            raise ValueError(f"VA 0x{va:08X} outside one XEX virtual section")
        if expected and section.name != expected:
            raise ValueError(
                f"VA 0x{va:08X} is in {section.name}, expected {expected}"
            )
        return section

    def offset(self, va: int, size: int = 1, expected: str | None = None):
        section = self.virtual_range(va, size, expected)
        offset = self.image.basefile_offset(va, size)
        return offset, section

    def read(self, va: int, size: int, expected: str | None = None) -> bytes:
        self.virtual_range(va, size, expected)
        return self.image.read_va(va, size)

    def u32(self, va: int, expected: str | None = None) -> int:
        return struct.unpack(">I", self.read(va, 4, expected))[0]

    def cstr(self, va: int, expected: str) -> str:
        section = self.virtual_range(va, 1, expected)
        within = va - self.base - section.virtual_address
        remaining = section.virtual_extent - within
        raw = self.read(va, min(256, remaining), expected)
        end = raw.find(b"\0")
        if end < 0:
            raise ValueError("unterminated class name")
        value = raw[:end].decode("ascii")
        if not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_:]*", value):
            raise ValueError("invalid class name")
        return value


def setup(pe: XexBasefile, pc: int) -> dict[int, int | None]:
    sequence = []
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
        immediate = word & 0xFFFF
        if opcode in (14, 15):
            old = 0 if ra == 0 else registers.get(ra)
            registers[rd] = (
                None
                if old is None
                else (old + (immediate << (16 if opcode == 15 else 0))) & 0xFFFFFFFF
            )
        elif opcode == 24:
            old = registers.get(rd)
            registers[ra] = None if old is None else old | immediate
        else:
            registers[ra] = registers.get(rd)
    return registers


def scan(pe: XexBasefile) -> list[dict]:
    text = pe.sec_by_name(".text")
    start = pe.base + text.virtual_address
    # The XEX basefile already places .text at its guest RVA. Do not use raw_pointer.
    code = pe.read(start, text.virtual_extent, ".text")
    rows = []
    for offset in range(0, len(code) - 3, 4):
        pc = start + offset
        word = struct.unpack_from(">I", code, offset)[0]
        if bl(word, pc) != TARGET:
            continue
        values = [setup(pe, pc).get(register) for register in range(3, 10)]
        if any(value is None for value in values):
            raise ValueError(f"unresolved factory ABI at 0x{pc:08X}")
        meta, callback0, callback1, callback2, flags, name_va, parent = map(int, values)
        name = pe.cstr(name_va, ".rdata")
        rows.append(
            {
                "call": pc,
                "meta": meta,
                "cbs": (callback0, callback1, callback2),
                "flags": flags,
                "nameva": name_va,
                "crc": zlib.crc32(name.encode("ascii")) & 0xFFFFFFFF,
                "parent": parent,
                "name": name,
            }
        )
    return rows


def validate(pe: XexBasefile, rows: list[dict]) -> None:
    if len(rows) != COUNT:
        raise ValueError(f"USA class registration count {len(rows)} != {COUNT}")

    names = set()
    metas = set()
    hashes = set()
    calls = set()
    by_meta = {}
    for row in rows:
        pe.offset(row["call"], 4, ".text")
        pe.offset(row["nameva"], 1, ".rdata")
        if (row["meta"] | row["parent"]) & 3:
            raise ValueError("class meta/parent not aligned in virtual .data")
        # These are runtime destination addresses, not source bytes to dereference.
        # The .data BSS tail remains valid guest virtual memory.
        pe.virtual_range(row["meta"], 4, ".data")
        pe.virtual_range(row["parent"], 4, ".data")
        if (
            row["name"] in names
            or row["meta"] in metas
            or row["crc"] in hashes
            or row["call"] in calls
        ):
            raise ValueError("duplicate class identity")
        if not 0 <= row["flags"] <= 0xFFFF:
            raise ValueError("registration word overflow")
        for callback in row["cbs"]:
            if callback & 3 or pe.sec(callback).name not in (".xidata", ".text"):
                raise ValueError(f"bad PPC callback token 0x{callback:08X}")
            pe.offset(callback, 1)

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
        seen = set()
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


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xex-basefile", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()

    image = XexBasefile(args.xex_basefile.read_bytes())
    rows = scan(image)
    validate(image, rows)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(render(rows), encoding="utf-8", newline="\n")
    print(
        f"PASS: {len(rows)} USA registrations; EStorable root; "
        "parent graph closed; XEX guest RVA reads verified"
    )


if __name__ == "__main__":
    main()
