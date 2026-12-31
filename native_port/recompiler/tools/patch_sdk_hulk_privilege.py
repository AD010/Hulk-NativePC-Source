#!/usr/bin/env python3
"""Restore XexCheckExecutablePrivilege semantics from the loaded USA XEX header."""
from __future__ import annotations

from pathlib import Path
import sys


SOURCE = Path("runtime/kernel/xboxkrnl.cpp")
OLD = """// privileges a title holds from its XEX header; none is granted beyond the defaults
KERNEL_EXPORT(0x194, XexCheckExecutablePrivilege) {
    LOGR("XexCheckExecutablePrivilege %u", a[0]);
    return 0;
}"""
NEW = """// XEX privilege arguments are bit positions in XEX_HEADER_SYSTEM_FLAGS.
KERNEL_EXPORT(0x194, XexCheckExecutablePrivilege) {
    const uint32_t privilege = a[0];
    constexpr uint32_t kXexHeaderSystemFlags = 0x00030000u;
    const uint32_t system_flags = XexHeaderField(kXexHeaderSystemFlags);
    const uint32_t granted = privilege < 32u ? ((system_flags >> privilege) & 1u) : 0u;
    LOGR("XexCheckExecutablePrivilege %u -> %u (system_flags=%08X)",
         privilege, granted, system_flags);
    return granted;
}"""
SIGNATURE = "KERNEL_EXPORT(0x194, XexCheckExecutablePrivilege)"
MARKER = "const uint32_t system_flags = XexHeaderField(kXexHeaderSystemFlags);"


def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    if source.count(NEW) == 1 and source.count(SIGNATURE) == 1:
        return source
    if source.count(MARKER) or source.count(SIGNATURE) != 1 or source.count(OLD) != 1:
        raise ValueError(
            "Pinned XEXRecomp privilege handler anchor mismatch "
            f"(old={source.count(OLD)}, signature={source.count(SIGNATURE)}, "
            f"patched_marker={source.count(MARKER)}; expected 1/1/0)"
        )
    updated = source.replace(OLD, NEW, 1)
    if updated.count(NEW) != 1 or updated.count(SIGNATURE) != 1:
        raise ValueError("XEX privilege patch failed its exact replacement check")
    return updated


def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("XEX privilege patch is not idempotent")
    if updated != original:
        path.write_text(updated, encoding="utf-8", newline="\n")


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_hulk_privilege.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("[HULK/XEX] XexCheckExecutablePrivilege now reads XEX_HEADER_SYSTEM_FLAGS")


if __name__ == "__main__":
    main()
