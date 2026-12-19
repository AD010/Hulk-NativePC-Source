#!/usr/bin/env python3
"""Verify USA XamContentResolve routes normal content and the isolated Hulk save stage."""
import sys
from pathlib import Path

from patch_sdk_6534_saves import normalize_symbolic_link_name, patch

def main():
    if len(sys.argv) != 2:
        raise SystemExit("Usage: test_patch_sdk_6534_content_resolve.py SDK_ROOT")
    path = Path(sys.argv[1]) / "runtime/xam/content.cpp"
    current = path.read_text(encoding="utf-8")
    rebuilt = patch(current)
    # The save patcher normalizes this one Windows.h symbol before applying
    # source pairs. The pinned SDK stores the normalized kernel helper name.
    canonical = normalize_symbolic_link_name(current)
    if rebuilt != canonical:
        raise SystemExit("Native Hulk content patch is not idempotent")
    if "CreateKernelSymbolicLink" not in current:
        raise SystemExit("Pinned content source did not retain the expected kernel link helper name")

    expected = (
        "XAM_EXPORT(0x268, XamContentResolve)",
        "const uint32_t capacity = a[3];",
        "mem::IsCommitted(static_cast<uint32_t>(page))",
        "path = PackagePath(a[0], data);",
        "path = g_hulk_mount->device + \"\\\\HULK.SAV\";",
        "::hulk::save::IsHulkSaveSlot(FileNameOf(data))",
        "std::memcpy(HostPtr(output), path.c_str(), path.size() + 1u);",
        "return kErrorInsufficientBuffer;",
    )
    for token in expected:
        if token not in current:
            raise SystemExit("Missing XamContentResolve contract: " + token)
    if current.count("XAM_EXPORT(0x268, XamContentResolve)") != 1:
        raise SystemExit("Duplicate XamContentResolve export")
    if "g_hulk_mount->device" not in current:
        raise SystemExit("Hulk save path is not bound to the isolated stage")
    print("USA XamContentResolve content paths, bounds and stage routing: PASS")

if __name__ == "__main__":
    main()
