#!/usr/bin/env python3
"""Verify the patched USA EndTiling wrapper preserves the original PPC body."""
import argparse
from pathlib import Path
import tomllib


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
    parser.add_argument("--layout", type=Path, required=True)
    args = parser.parse_args()
    with args.layout.open("rb") as stream:
        layout = tomllib.load(stream)["layout"]
    expected_layout = {
        "Device_TilingFlags": 0x2ABC,
        "Device_GpuFlags": 0x2ABD,
        "Device_GpuFlagCpuFences": 0x02,
        "Device_Writeback": 0x2A90,
        "Device_Fence": 0x2A9C,
    }
    for key, expected in expected_layout.items():
        if layout.get(key) != expected:
            raise SystemExit(f"USA 6534 CPU-fence/tiling layout mismatch: {key}")

    source_path = args.sdk / "runtime" / "xdk" / "d3d9.cpp"
    source = source_path.read_text(encoding="utf-8")

    marker = "PPC_FUNC(GUEST(D3DDevice_EndTiling))"
    body = extract_body(source, marker)
    make_space = extract_body(source, "PPC_FUNC(GUEST(D3D_MakeSpace))")

    if source.count("PPC_EXTERN_FUNC(GUEST_ORIG(D3DDevice_EndTiling));") != 1:
        raise SystemExit("original EndTiling import missing or duplicated")
    if source.count("PPC_EXTERN_FUNC(GUEST_ORIG(D3D_MakeSpace));") != 1:
        raise SystemExit("original MakeSpace import missing or duplicated")
    required_fence_source = (
        "XDK_VALUE kDevGpuFlags = XDK_Device_GpuFlags;",
        "XDK_VALUE kGpuFlagCpuFences = XDK_Device_GpuFlagCpuFences;",
        "void UseCpuFences(uint32_t dev) { W8(dev + kDevGpuFlags, R8(dev + kDevGpuFlags) | kGpuFlagCpuFences); }",
    )
    if any(token not in source for token in required_fence_source):
        raise SystemExit("pinned SDK CPU-fence field mapping changed")
    if "HLE_FUNC(D3D_MakeSpace)" in source:
        raise SystemExit("generic scratch-ring MakeSpace HLE must not remain active")
    make_space_required = (
        "const uint32_t dev = uint32_t(ctx.r[3]);",
        "UseCpuFences(dev);",
        "GUEST_ORIG(D3D_MakeSpace)(ctx, base);",
        "if (XDK_Device_KickFences == 1)",
        "W32(dev + kDevFence, R32(dev + kDevFence) + 2);",
        "const uint32_t writeback = R32(dev + kDevWriteback);",
        "PassFence(writeback, R32(dev + kDevFence) - 2);",
    )
    make_space_positions = [make_space.find(token) for token in make_space_required]
    if any(position < 0 for position in make_space_positions):
        raise SystemExit("MakeSpace wrapper is missing original allocation or native fence stages")
    if make_space_positions != sorted(make_space_positions):
        raise SystemExit("MakeSpace allocation/fence ordering changed")
    if "ctx.r[3] =" in make_space or "return" in make_space:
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
    print("USA EndTiling/MakeSpace wrappers: original PPC dispatch, native-fence handoff and 6534 byte offsets verified")


if __name__ == "__main__":
    main()
