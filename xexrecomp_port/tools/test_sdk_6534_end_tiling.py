#!/usr/bin/env python3
"""Verify the patched USA EndTiling wrapper preserves the original PPC body."""
import argparse
from pathlib import Path


def extract_body(source: str, marker: str) -> str:
    if source.count(marker) != 1:
        raise SystemExit(f"expected exactly one {marker!r}")
    start = source.index(marker)
    brace = source.index("{", start)
    depth = 0
    for index in range(brace, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[brace + 1:index]
    raise SystemExit("unterminated EndTiling wrapper")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, required=True)
    args = parser.parse_args()
    source_path = args.sdk / "runtime" / "xdk" / "d3d9.cpp"
    source = source_path.read_text(encoding="utf-8")

    marker = "PPC_FUNC(GUEST(D3DDevice_EndTiling))"
    body = extract_body(source, marker)
    make_space = extract_body(source, "PPC_FUNC(GUEST(D3D_MakeSpace))")

    if source.count("PPC_EXTERN_FUNC(GUEST_ORIG(D3DDevice_EndTiling));") != 1:
        raise SystemExit("original EndTiling import missing or duplicated")
    if source.count("PPC_EXTERN_FUNC(GUEST_ORIG(D3D_MakeSpace));") != 1:
        raise SystemExit("original MakeSpace import missing or duplicated")
    if "HLE_FUNC(D3D_MakeSpace)" in source:
        raise SystemExit("generic scratch-ring MakeSpace HLE must not remain active")
    if "GUEST_ORIG(D3D_MakeSpace)(ctx, base);" not in make_space:
        raise SystemExit("MakeSpace must dispatch to the original USA PPC body")
    if "return" in make_space:
        raise SystemExit("MakeSpace wrapper must preserve the guest return register")
    if "HLE_FUNC(D3DDevice_EndTiling)" in source:
        raise SystemExit("generic union-of-tiles HLE must not remain active")
    required = (
        "const uint32_t dev = uint32_t(ctx.r[3]);",
        "FlushVertices(dev);",
        "GUEST_ORIG(D3DDevice_EndTiling)(ctx, base);",
        "g_tiling = {};",
    )
    positions = [body.find(token) for token in required]
    if any(position < 0 for position in positions):
        raise SystemExit("EndTiling wrapper is missing a required stage")
    if positions != sorted(positions):
        raise SystemExit("EndTiling flush/original/cleanup order changed")
    if "Union(" in body or "ResolveTo(" in body:
        raise SystemExit("wrapper must leave per-tile resolve logic in original PPC")
    if "ctx.r[3] =" in body or "return 0" in body:
        raise SystemExit("wrapper must preserve the original PPC return value")
    print("USA EndTiling/MakeSpace wrappers: original PPC dispatch and result preservation verified")


if __name__ == "__main__":
    main()
