#!/usr/bin/env python3
"""Audit the USA indirect switch against the XEX-loaded PE image and generated PPC."""
from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import re
import struct
import sys
import tomllib

ROOT = Path(__file__).resolve().parents[1]
CONFIG = ROOT / "config" / "game.toml"
TARGETS = (0x8287BFC0, 0x8287C800, 0x8287CDF0)
SWITCH = 0x8234E45C
SWITCH_TABLE = 0x8201FCB8
SWITCH_BASE = 0x82342A60
SWITCH_DELTAS = (
    0x0000, 0x0094, 0x0140, 0x01EC, 0x0284, 0x0338, 0x03AC, 0x0478,
    0x002C, 0x002C, 0x002C, 0x002C, 0x002C, 0x002C, 0x002C, 0x002C,
    0x0070, 0x0034, 0x0050, 0x0044, 0x005C, 0x0068,
)
SWITCH_TARGETS = {SWITCH_BASE + delta for delta in SWITCH_DELTAS}
EXPECTED_MAPPED_SHA256 = (
    "aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29"
)
EXPECTED_DISPATCH_WORDS = (
    0x3D808202,  # lis r12,0x8202
    0x398CFCB8,  # addi r12,r12,-840 -> 0x8201FCB8
    0x5560083C,  # slwi r0,r11,1
    0x7C0C022E,  # lhzx r0,r12,r0
    0x3D808234,  # lis r12,0x8234
    0x398C2A60,  # addi r12,r12,0x2A60 -> 0x82342A60
    0x7D8C0214,  # add r12,r12,r0
    0x7D8903A6,  # mtctr r12
    0x60000000,  # nop
    0x4E800420,  # bctr
)


def pe_file_offset(image: bytes, image_base: int,
                    sections: list[tuple[str, int, int, int, int]],
                    address: int, size: int) -> tuple[int, str]:
    """Resolve a guest VA in the decrypted PE file image via section raw data.

    The authenticated USA input is a decrypted PE *file image*, not a
    reconstructed loaded image. Every section must be addressed through its
    own PointerToRawData + (RVA - VirtualAddress); no global RVA shortcut.
    """
    if address < image_base or size <= 0:
        raise ValueError(f"invalid PE-file VA range: {address:08X}+{size:X}")
    rva = address - image_base
    matches = []
    for name, virtual_size, virtual_address, raw_size, raw_pointer in sections:
        extent = virtual_size or raw_size
        if virtual_address <= rva and rva + size <= virtual_address + extent:
            within = rva - virtual_address
            if within + size > raw_size:
                raise ValueError(f"VA {address:08X}+{size:X} is not file-backed in {name}")
            matches.append((raw_pointer + within, name))
    if len(matches) != 1:
        raise ValueError(f"VA {address:08X}+{size:X} is not in one unique PE file section")
    offset, name = matches[0]
    if offset > len(image) or size > len(image) - offset:
        raise ValueError(f"PE file section {name} exceeds the authenticated USA image")
    return offset, name


def parse_pe_sections(image: bytes) -> tuple[int, list[tuple[str, int, int, int, int]]]:
    if len(image) < 0x100 or image[:2] != b"MZ":
        raise ValueError("USA mapped input is not a PE image")
    pe_offset = struct.unpack_from("<I", image, 0x3C)[0]
    if pe_offset + 24 > len(image) or image[pe_offset:pe_offset + 4] != b"PE\0\0":
        raise ValueError("USA mapped input has an invalid PE signature")
    section_count = struct.unpack_from("<H", image, pe_offset + 6)[0]
    optional_size = struct.unpack_from("<H", image, pe_offset + 20)[0]
    optional = pe_offset + 24
    if optional + optional_size > len(image) or optional_size < 32:
        raise ValueError("USA mapped input has a truncated PE optional header")
    if struct.unpack_from("<H", image, optional)[0] != 0x10B:
        raise ValueError("USA XEX input is expected to contain a PE32 PPC image")
    image_base = struct.unpack_from("<I", image, optional + 28)[0]
    section_table = optional + optional_size
    if section_table + section_count * 40 > len(image):
        raise ValueError("USA mapped input has a truncated section table")

    sections = []
    for index in range(section_count):
        at = section_table + index * 40
        name = image[at:at + 8].split(b"\0", 1)[0].decode("ascii", errors="strict")
        virtual_size, virtual_address, raw_size, raw_pointer = struct.unpack_from("<IIII", image, at + 8)
        if raw_pointer + raw_size > len(image):
            raise ValueError(f"PE section {name} raw-file metadata exceeds the authenticated USA basefile")
        sections.append((name, virtual_size, virtual_address, raw_size, raw_pointer))
    return image_base, sections


def audit_original_pe(path: Path, config_targets: set[int]) -> None:
    image = path.read_bytes()
    digest = hashlib.sha256(image).hexdigest()
    if digest != EXPECTED_MAPPED_SHA256:
        raise ValueError(f"wrong authenticated USA mapped-image digest: {digest}")
    image_base, sections = parse_pe_sections(image)

    dispatch_offset, dispatch_section = pe_file_offset(
        image, image_base, sections, 0x8234E438, len(EXPECTED_DISPATCH_WORDS) * 4
    )
    dispatch_words = struct.unpack_from(">" + "I" * len(EXPECTED_DISPATCH_WORDS), image, dispatch_offset)
    if dispatch_words != EXPECTED_DISPATCH_WORDS:
        # Also retain the old RVA-direct observation as a diagnostic only.
        # CP377 proved that this input is a PE file image, so these bytes are
        # not the guest instructions and must never authorize codegen.
        rva_offset = 0x8234E438 - image_base
        rva_observation = "out-of-file"
        if rva_offset + len(EXPECTED_DISPATCH_WORDS) * 4 <= len(image):
            rva_words = struct.unpack_from(
                ">" + "I" * len(EXPECTED_DISPATCH_WORDS), image, rva_offset
            )
            rva_observation = ", ".join(f"{word:08X}" for word in rva_words)
        raise ValueError(
            "USA switch instruction sequence mismatch at 8234E438; "
            "section-correct PE-raw words="
            + ", ".join(f"{word:08X}" for word in dispatch_words)
            + "; invalid RVA-direct diagnostic="
            + rva_observation
        )
    if 0x8234E438 + (len(EXPECTED_DISPATCH_WORDS) - 1) * 4 != SWITCH:
        raise ValueError("switch metadata does not identify the final bctr instruction")
    if dispatch_section != ".text":
        raise ValueError(f"USA switch dispatcher unexpectedly resides in {dispatch_section}")

    old_offset, old_section = pe_file_offset(image, image_base, sections, 0x82342A5C, 4)
    old_word = struct.unpack_from(">I", image, old_offset)[0]
    if old_word != 0x9181FFF8:
        raise ValueError(f"old mistaken address 82342A5C changed unexpectedly: {old_word:08X}")
    if old_section != ".text":
        raise ValueError("old mistaken switch address is not in .text")

    table_offset, table_section = pe_file_offset(image, image_base, sections, SWITCH_TABLE, 44)
    table = struct.unpack_from(">22H", image, table_offset)
    if table != SWITCH_DELTAS:
        raise ValueError(
            "USA halfword switch table mismatch at 8201FCB8: "
            + ", ".join(f"{value:04X}" for value in table)
        )
    if table_section != ".rdata":
        raise ValueError(f"USA switch table unexpectedly resides in {table_section}")
    if config_targets != SWITCH_TARGETS:
        raise ValueError("game.toml switch targets differ from the original USA table")
    print(
        "[HULK/XEX-INDIRECT-PE] PASS: authentic XEX-loaded USA PE, "
        f"{len(table)} halfword entries, bctr={SWITCH:08X}, table={SWITCH_TABLE:08X}"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--config-only", action="store_true")
    parser.add_argument("--mapped-image", type=Path)
    parser.add_argument("--mapping", type=Path, default=ROOT / "generated/game/ppc_func_mapping.cpp")
    args = parser.parse_args()

    config = tomllib.loads(CONFIG.read_text(encoding="utf-8"))
    switches = [entry for entry in config.get("switch", []) if entry.get("at") == SWITCH]
    if len(switches) != 1 or set(switches[0]["targets"]) != SWITCH_TARGETS:
        raise ValueError(f"incorrect USA switch dispatch metadata at {SWITCH:08X}")
    if len(config.get("switch", [])) != 1:
        raise ValueError("unexpected additional USA [[switch]] records")

    if args.mapped_image is not None:
        audit_original_pe(args.mapped_image, set(switches[0]["targets"]))

    if args.config_only:
        print(f"[HULK/XEX-INDIRECT-CONFIG] PASS: bctr={SWITCH:08X}, {len(SWITCH_TARGETS)} unique destinations")
        return 0

    mapping = args.mapping.read_text(encoding="utf-8")
    symbols = (args.mapping.parent / "image_symbols.h").read_text(encoding="utf-8")
    if "#define IMP_D3D_MakeSpace __imp__sub_82886428" not in symbols:
        raise ValueError("original USA MakeSpace body is unavailable")

    for target in TARGETS:
        entries = [entry for entry in config.get("function", []) if entry.get("at") == target]
        if len(entries) != 1:
            raise ValueError(f"expected one explicit seed for {target:08X}, found {len(entries)}")
        name = f"{target:08X}"
        rows = re.findall(
            rf"\{{\s*0x{name}u\s*,\s*sub_{name}\s*,\s*__imp__sub_{name}\s*\}}", mapping
        )
        if len(rows) != 1:
            raise ValueError(f"expected one generated indirect dispatch entry for {name}, found {len(rows)}")

    for path in args.mapping.parent.glob("ppc_recomp.*.cpp"):
        source = path.read_text(encoding="utf-8")
        marker = f"// {SWITCH:08X} bcctr"
        if marker not in source:
            continue
        dispatch = source.split(marker, 1)[1][:5000]
        if not all(f"case 0x{target:X}u:" in dispatch for target in SWITCH_TARGETS):
            raise ValueError("generated USA switch lacks original halfword-table destinations")
        print(
            "[HULK/XEX-INDIRECT-CODEGEN] PASS: "
            + ", ".join(f"{target:08X}" for target in sorted(TARGETS))
        )
        return 0
    raise ValueError(f"generated USA switch body {SWITCH:08X} is missing")


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, struct.error, KeyError) as exc:
        print(f"[HULK/XEX-INDIRECT-CODEGEN] FAIL: {exc}", file=sys.stderr)
        sys.exit(1)
