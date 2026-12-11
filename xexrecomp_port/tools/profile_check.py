#!/usr/bin/env python3
"""Pin the USA source; verify direct SDK scanning, or block premature game builds."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile
import tomllib

ROOT = Path(__file__).resolve().parents[1]
PIN = "346a73690303f6633bfdaf9850e78793fe07cdbfb8f849b89fbee320630b11f0"
# Derived from pinned runtime/xdk/d3d9.cpp RequireLayout. Missing keys
# intentionally remain missing; 0xFFFFFFFF is the SDK's unknown sentinel.
CORE = """Device_FetchConstants Device_VsConstants Device_BoolConstants
Device_LoopConstants Device_Reg2000 Device_Reg2080 Device_Reg2100 Device_Reg2180
Device_Reg2200 Device_Reg2280 Device_Reg2300 Device_Reg2380 Device_Writeback
Device_Fence Device_GpuFlags Device_GpuFlagCpuFences Device_VertexDeclaration
Device_IndexBuffer Device_RenderTargets Device_DepthStencil Device_StreamStrides
Device_PixelShader Device_VertexShader Device_RingWrite Device_RingSegmentEnd
Device_RingLimit Device_RingBase Device_RingSegment Device_RingSegmentStart
Device_RingSegmentCursor Device_RingSegmentCursorLimit
Texture_FetchConstant VertexDeclaration_Count VertexDeclaration_Elements
IndexBuffer_Format IndexBuffer_Address Query_Type Query_OcclusionDataAddress Query_OcclusionTileCount Shader_Magic Shader_Info
ShaderInfo_ProgramControl ShaderInfo_ContextMisc ShaderInfo_Interpolators
PixelInfo_Inputs VertexInfo_Skip VertexInfo_ElementCount VertexInfo_Elements""".split()
TILING = """Device_TilingFlags Device_TilingOn Device_TileCount Device_TileRects
Device_TileRectsAligned Device_TileRectsAlignedStride Device_TilingTargets
Device_TilingExtent""".split()
# Required at the direct runtime boundary, not inferred from similar SDKs.
REQUIRED_SYMBOLS = """D3DDevice_DrawVertices D3DDevice_DrawIndexedVertices
D3DDevice_ClearF D3DDevice_Resolve D3DDevice_Swap D3D_MakeSpace
D3D_WaitForGpu D3DDevice_DrawVerticesUP D3DQuery_Issue D3DQuery_GetData
D3DDevice_SetPredication D3DDevice_SetViewport D3DDevice_BeginTiling
D3DDevice_EndTiling D3DDevice_BeginVertices D3DDevice_BeginIndexedVertices
D3DDevice_DrawIndexedVerticesUP D3DQuery_Release""".split()

def read(path):
    with path.open("rb") as f:
        return tomllib.load(f)

def validate_input(path):
    with path.open("rb") as f:
        actual = hashlib.file_digest(f, "sha256").hexdigest()
    if actual != PIN:
        raise ValueError("Not the pinned USA XEX; never install these hooks in another release")

def missing(layout, symbols):
    def known(key):
        return type(layout.get(key)) is int and 0 <= layout[key] < 0xffffffff
    required = set(CORE + TILING)
    required.add("ShaderInfo_CodeSize" if known("ShaderInfo_Code") else "Shader_CodeSize")
    if known("Device_RingBase"):
        required.update(("Device_RingSegment", "Device_RingSegmentEnd", "Device_RingLimit"))
    return (sorted(k for k in required if not known(k)),
            sorted(k for k in REQUIRED_SYMBOLS if not symbols.get(k)))

def scan(exe, sdk, xex, expected):
    with tempfile.TemporaryDirectory(prefix="hulk-xdk6534-") as td:
        output = Path(td) / "scan.toml"
        subprocess.run([str(exe.resolve()), str(xex.resolve()), str(sdk.resolve() / "xdk"),
                        "--library", "HulkXexNative.dll", "--out", str(output)], check=True)
        result = read(output)
        if result["xex"].get("xdk") != 6534:
            raise ValueError("SDK scanner selected a different XDK")
        if result["symbols"] != expected:
            raise ValueError("SDK scan does not match the curated USA symbol map")
        print(f"Official SDK scanner verified {len(expected)} named functions")

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--xex", type=Path, required=True)
    ap.add_argument("--scan", type=Path)
    ap.add_argument("--sdk", type=Path)
    gates = ap.add_mutually_exclusive_group()
    gates.add_argument("--require-layout", action="store_true")
    gates.add_argument("--require-runtime", action="store_true")
    a = ap.parse_args()
    validate_input(a.xex)
    cfg = read(ROOT / "config/game.toml")
    layout = read(ROOT / "profile/6534/layout.toml")["layout"]
    sigs = read(ROOT / "profile/6534/signatures.toml")["symbols"]
    symbols = cfg["symbols"]
    expected_query_layout = {"Query_OcclusionDataAddress": 0x1C, "Query_OcclusionTileCount": 0x94}
    expected_ring_layout = {
        "Device_RingWrite": 0x30,
        "Device_RingSegmentEnd": 0x34,
        "Device_RingLimit": 0x38,
        "Device_RingBase": 0x3A38,
        "Device_RingSegment": 0x3A40,
        "Device_RingSegmentStart": 0x3A50,
        "Device_RingSegmentCursor": 0x3A54,
        "Device_RingSegmentCursorLimit": 0x3A58,
    }
    for key, value in expected_ring_layout.items():
        if layout.get(key) != value:
            raise ValueError(f"USA XDK 6534 ring layout mismatch: {key}")
    for key, value in expected_query_layout.items():
        if layout.get(key) != value:
            raise ValueError(f"USA XDK 6534 query layout mismatch: {key}")
    if set(sigs) != set(symbols):
        raise ValueError("Signature/config divergence")
    if a.scan:
        if not a.sdk:
            ap.error("--scan requires --sdk")
        scan(a.scan, a.sdk, a.xex, symbols)
    ml, ms = missing(layout, symbols)
    print(f"{len(layout)} layout entries; {len(symbols)} named functions")
    print("Missing layout keys:", ", ".join(ml) or "none")
    print("Missing runtime symbols:", ", ".join(ms) or "none")
    # A complete field list would still not certify matching 6534
    # synchronization/tiling semantics or the runtime/engine regression gate.
    if (a.require_layout or a.require_runtime) and (ml or ms):
        raise SystemExit("Partial XDK profile; direct runtime blocked")
    if a.require_runtime:
        raise SystemExit("6534 HLE ABI and game regressions not yet certified")

if __name__ == "__main__":
    main()
