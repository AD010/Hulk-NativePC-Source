#!/usr/bin/env python3
"""Audit the USA indirect switch in the authenticated XEX guest-address basefile."""
from __future__ import annotations

import argparse
from pathlib import Path
import re
import struct
import sys
import tomllib

ROOT = Path(__file__).resolve().parents[1]
REPOSITORY_ROOT = ROOT.parents[1]
sys.path.insert(0, str(REPOSITORY_ROOT / "ci"))
from hulk_xex_basefile_image import XEXBasefileImage, XEXBasefileError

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
EXPECTED_XEX_BASEFILE_SHA256 = (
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


def _decode_addis_addi_address(addis: int, addi: int) -> int | None:
    if (addis & 0xFFFF0000) != 0x3D800000 or (addi & 0xFFFF0000) != 0x398C0000:
        return None
    high = (addis & 0xFFFF) << 16
    low = addi & 0xFFFF
    if low & 0x8000:
        low -= 0x10000
    return (high + low) & 0xFFFFFFFF



def _format_words(words: tuple[int, ...]) -> str:
    return ", ".join(f"{word:08X}" for word in words)


def audit_original_xex_basefile(path: Path, config_targets: set[int]) -> None:
    image = XEXBasefileImage.parse(
        path.read_bytes(),
        expected_sha256=EXPECTED_XEX_BASEFILE_SHA256,
        expected_base=0x82000000,
        expected_machine=0x01F2,
    )

    dispatch_site = SWITCH - (len(EXPECTED_DISPATCH_WORDS) - 1) * 4
    dispatch_size = len(EXPECTED_DISPATCH_WORDS) * 4
    dispatch_section = image.section_at(dispatch_site, dispatch_size)
    if dispatch_section is None:
        raise ValueError(
            f"USA switch dispatcher is not contained in one XEX section: "
            f"0x{dispatch_site:08X}+0x{dispatch_size:X}"
        )
    dispatch_words = struct.unpack(
        ">" + "I" * len(EXPECTED_DISPATCH_WORDS),
        image.read_va(dispatch_site, dispatch_size),
    )
    if dispatch_words != EXPECTED_DISPATCH_WORDS:
        raise ValueError(
            f"authenticated XEX basefile switch bytes mismatch at 0x{dispatch_site:08X}; "
            f"guest-address words={_format_words(dispatch_words)}"
        )
    if dispatch_section.name != ".text":
        raise ValueError(
            f"USA switch dispatcher unexpectedly resides in {dispatch_section.name}"
        )

    table_section = image.section_at(SWITCH_TABLE, 44)
    if table_section is None:
        raise ValueError("USA switch table is not contained in one XEX section")
    table = struct.unpack(">22H", image.read_va(SWITCH_TABLE, 44))
    if table != SWITCH_DELTAS:
        raise ValueError(
            "USA XEX basefile halfword switch table mismatch at 8201FCB8: "
            + ", ".join(f"{value:04X}" for value in table)
        )
    if table_section.name != ".rdata":
        raise ValueError(
            f"USA switch table unexpectedly resides in {table_section.name}"
        )
    if config_targets != SWITCH_TARGETS:
        raise ValueError("game.toml switch targets differ from the original USA table")
    print(
        "[HULK/XEX-INDIRECT-BASEFILE] PASS: CP401 guest-VA reads, "
        f"{len(table)} halfword entries, bctr={SWITCH:08X}, table={SWITCH_TABLE:08X}"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--config-only", action="store_true")
    parser.add_argument("--xex-basefile", type=Path)
    parser.add_argument("--mapping", type=Path, default=ROOT / "generated/game/ppc_func_mapping.cpp")
    args = parser.parse_args()

    config = tomllib.loads(CONFIG.read_text(encoding="utf-8"))
    switches = [entry for entry in config.get("switch", []) if entry.get("at") == SWITCH]
    if len(switches) != 1 or set(switches[0]["targets"]) != SWITCH_TARGETS:
        raise ValueError(f"incorrect USA switch dispatch metadata at {SWITCH:08X}")
    if len(config.get("switch", [])) != 1:
        raise ValueError("unexpected additional USA [[switch]] records")

    if args.xex_basefile is not None:
        audit_original_xex_basefile(args.xex_basefile, set(switches[0]["targets"]))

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
    except (OSError, ValueError, struct.error, KeyError, XEXBasefileError) as exc:
        print(f"[HULK/XEX-INDIRECT-CODEGEN] FAIL: {exc}", file=sys.stderr)
        sys.exit(1)
