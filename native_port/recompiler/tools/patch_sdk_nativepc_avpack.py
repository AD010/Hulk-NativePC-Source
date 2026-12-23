#!/usr/bin/env python3
"""Map the Windows desktop output to an XAVPACK value accepted by the USA title."""
from pathlib import Path
import sys

SOURCE = Path("runtime/xam/xam.cpp")
AVPACK_VALUES_ACCEPTED_BY_USA_STARTUP = (3, 6, 8, 4)
HDMI_AVPACK = 8
OLD = "XAM_EXPORT(0x3CB, XGetAVPack) { return 1; }  // component, high definition"
NEW = "XAM_EXPORT(0x3CB, XGetAVPack) { return 8; }  // NativePC digital desktop output: HDMI"
SIGNATURE = "XAM_EXPORT(0x3CB, XGetAVPack)"

def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    if source.count(NEW) == 1 and source.count(SIGNATURE) == 1:
        return source
    if source.count(OLD) != 1 or source.count(SIGNATURE) != 1:
        raise ValueError(
            "Pinned XGetAVPack source anchor mismatch "
            f"(old={source.count(OLD)}, signature={source.count(SIGNATURE)}, expected 1 each)"
        )
    result = source.replace(OLD, NEW, 1)
    if result.count(NEW) != 1 or result.count(SIGNATURE) != 1:
        raise ValueError("XGetAVPack replacement failed its uniqueness check")
    return result

def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    if not path.is_file():
        raise FileNotFoundError(f"Pinned XAM source file is missing: {path}")
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("XGetAVPack patch is not idempotent")
    if updated != original:
        path.write_text(updated, encoding="utf-8", newline="\n")

def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_nativepc_avpack.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("[HULK/NATIVEPC] USA startup AV-pack mapped to digital HDMI value 8")

if __name__ == "__main__":
    main()
