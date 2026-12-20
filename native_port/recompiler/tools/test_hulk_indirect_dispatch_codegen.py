#!/usr/bin/env python3
"""Check that the USA startup's indirect XDK leaves survive code generation."""
import argparse
from pathlib import Path
import re
import tomllib

ROOT = Path(__file__).resolve().parents[1]
TARGETS = (0x8287BFC0, 0x8287C800, 0x8287CDF0)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--config-only", action="store_true")
    parser.add_argument("--mapping", type=Path, default=ROOT / "generated/game/ppc_func_mapping.cpp")
    args = parser.parse_args()
    config = tomllib.loads((ROOT / "config/game.toml").read_text(encoding="utf-8"))
    mapping = "" if args.config_only else args.mapping.read_text(encoding="utf-8")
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
    print("[HULK/XEX-INDIRECT-CODEGEN] PASS: " + ", ".join(f"{t:08X}" for t in TARGETS))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
