#!/usr/bin/env python3
"""Backport the USA XConfig video-flags contract into the pinned XEXRecomp SDK."""
from __future__ import annotations

from pathlib import Path
import sys


SOURCE = Path("runtime/kernel/xboxkrnl.cpp")
LANGUAGE_OLD = "constexpr uint16_t kUserLanguage = 9;"
LANGUAGE_NEW = LANGUAGE_OLD + "\nconstexpr uint16_t kUserVideoFlags = 10;"
VIDEO_MARKER = "constexpr uint16_t kUserVideoFlags = 10;"
FUNCTION_OLD = """KERNEL_EXPORT(0x10, ExGetXConfigSetting) {
    uint16_t category = uint16_t(a[0]);
    uint16_t setting = uint16_t(a[1]);
    uint32_t size = a[3] & 0xFFFF;
    if (category == kUserCategory && setting == kUserLanguage && a[2] && size >= 4) {
        W32(a[2], app::BootLanguage());
        if (a[4]) W16(a[4], 4);
        return kSuccess;
    }
    static std::mutex lock;
    static std::set<uint32_t> seen;
    {
        std::lock_guard<std::mutex> guard(lock);
        if (seen.insert(uint32_t(category) << 16 | setting).second)
            LOGR("ExGetXConfigSetting category %u setting %u, %u bytes read as zero", category, setting, size);
    }
    if (a[2]) std::memset(HostPtr(a[2]), 0, size);
    if (a[4]) W16(a[4], uint16_t(size));
    return kSuccess;
}"""
FUNCTION_NEW = """KERNEL_EXPORT(0x10, ExGetXConfigSetting) {
    uint16_t category = uint16_t(a[0]);
    uint16_t setting = uint16_t(a[1]);
    uint32_t size = a[3] & 0xFFFF;
    if (category == kUserCategory && setting == kUserLanguage && a[2] && size >= 4) {
        W32(a[2], app::BootLanguage());
        if (a[4]) W16(a[4], 4);
        return kSuccess;
    }
    if (category == kUserCategory && setting == kUserVideoFlags) {
        // XCONFIG_USER_VIDEO_FLAGS (category 3, setting 10) is a DWORD.
        // Match Xenia's XCONFIG_USER_VIDEO_FLAGS DWORD exactly.
        constexpr uint32_t kVideoFlags = 0x00040000u;
        constexpr uint32_t kInvalidParameter3 = 0xC00000F1u;
        if (a[2]) {
            if (size < 4u) {
                if (a[4]) W16(a[4], 0);
                return kBufferTooSmall;
            }
            LOGR("ExGetXConfigSetting category 3 setting 10 -> %08X (size=%u callsite=%08X)",
                 kVideoFlags, size, uint32_t(ctx.lr) - 4u);
            W32(a[2], kVideoFlags);
        } else if (size != 0u) {
            if (a[4]) W16(a[4], 0);
            return kInvalidParameter3;
        }
        if (a[4]) W16(a[4], 4);
        return kSuccess;
    }
    static std::mutex lock;
    static std::set<uint32_t> seen;
    {
        std::lock_guard<std::mutex> guard(lock);
        if (seen.insert(uint32_t(category) << 16 | setting).second)
            LOGR("ExGetXConfigSetting category %u setting %u, %u bytes read as zero", category, setting, size);
    }
    if (a[2]) std::memset(HostPtr(a[2]), 0, size);
    if (a[4]) W16(a[4], uint16_t(size));
    return kSuccess;
}"""


def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"pinned XEXRecomp {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)


def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    if VIDEO_MARKER in source:
        if source.count(VIDEO_MARKER) == 1 and source.count("kVideoFlags = 0x00040000u") == 1:
            return source
        raise ValueError("partial or conflicting USA XConfig video-flags patch")
    source = replace_once(source, LANGUAGE_OLD, LANGUAGE_NEW, "XConfig language/video constants")
    source = replace_once(source, FUNCTION_OLD, FUNCTION_NEW, "ExGetXConfigSetting")
    if source.count(VIDEO_MARKER) != 1:
        raise ValueError("USA XConfig video-flags patch did not install exactly one constant")
    return source


def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("USA XConfig video-flags patch is not idempotent")
    path.write_text(updated, encoding="utf-8", newline="\n")


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_hulk_xconfig.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("[HULK/XCONFIG] USA XCONFIG_USER_VIDEO_FLAGS now returns the source-backed 0x00040000 DWORD")


if __name__ == "__main__":
    main()
