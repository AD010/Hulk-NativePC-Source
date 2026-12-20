#!/usr/bin/env python3
"""Check that the USA startup's indirect XDK leaves survive code generation."""
import argparse
from pathlib import Path
import re
import tomllib

ROOT = Path(__file__).resolve().parents[1]
TARGETS = (0x8287BFC0, 0x8287C800, 0x8287CDF0)
SWITCH = 0x82342A5C
SWITCH_DELTAS = (0, 0x94, 0x140, 0x1EC, 0x284, 0x338, 0x3AC, 0x478,
                 *([0x2C] * 8), 0x70, 0x34, 0x50, 0x44, 0x5C, 0x68)
SWITCH_TARGETS = {0x82342A60 + delta for delta in SWITCH_DELTAS}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--config-only", action="store_true")
    parser.add_argument("--mapping", type=Path, default=ROOT / "generated/game/ppc_func_mapping.cpp")
    args = parser.parse_args()
    config = tomllib.loads((ROOT / "config/game.toml").read_text(encoding="utf-8"))
    switches = [s for s in config.get("switch", []) if s.get("at") == SWITCH]
    if len(switches) != 1 or set(switches[0]["targets"]) != SWITCH_TARGETS:
        raise ValueError(f"incorrect USA halfword switch targets at {SWITCH:08X}")
    mapping = "" if args.config_only else args.mapping.read_text(encoding="utf-8")
    if not args.config_only:
        symbols = (args.mapping.parent / "image_symbols.h").read_text(encoding="utf-8")
        if "#define IMP_D3D_MakeSpace __imp__sub_82886428" not in symbols:
            raise ValueError("original USA MakeSpace body is unavailable")
    for target in TARGETS:
        entries = [f for f in config.get("function", []) if f.get("at") == target]
        if len(entries) != 1:
            raise ValueError(f"expected one explicit seed for {target:08X}, found {len(entries)}")
        if not args.config_only:
            name = f"{target:08X}"
            rows = re.findall(
                rf"\{{\s*0x{name}u\s*,\s*sub_{name}\s*,\s*__imp__sub_{name}\s*\}}", mapping
            )
            if len(rows) != 1:
                raise ValueError(f"expected one generated indirect dispatch entry for {name}, found {len(rows)}")
    if not args.config_only:
        for path in args.mapping.parent.glob("ppc_recomp.*.cpp"):
            source = path.read_text(encoding="utf-8")
            marker = "// 82342A5C bcctr"
            if marker not in source:
                continue
            dispatch = source.split(marker, 1)[1][:5000]
            if not all(f"case 0x{target:X}u:" in dispatch for target in SWITCH_TARGETS):
                raise ValueError("generated USA switch lacks original table destinations")
            break
        else:
            raise ValueError("generated USA switch body is missing")
    print("[HULK/XEX-INDIRECT-CODEGEN] PASS: " + ", ".join(f"{t:08X}" for t in TARGETS))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
