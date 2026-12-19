#!/usr/bin/env python3
"""Install the USA RtlCompareMemory byte-count import in pinned XEXRecomp."""
from pathlib import Path
import sys

SOURCE = Path("runtime/kernel/rtl.cpp")
HEADER_SOURCE = Path(__file__).resolve().parents[2] / "src" / "sdk" / "hulk_rtl_compare_memory.h"
HEADER_DEST = Path("runtime/kernel/hulk_rtl_compare_memory.h")
INCLUDE_OLD = '#include "kernel/exports.h"\n'
INCLUDE_NEW = INCLUDE_OLD + '#include "hulk_rtl_compare_memory.h"\n'
EXPORT_OLD = 'KERNEL_EXPORT(0x11B, RtlCompareMemoryUlong) {'
EXPORT_NEW = """// USA caller 0x824D3A88 supplies source1 in r3, source2 in r4 and
// length in r5. This returns the total count of equal byte positions.
KERNEL_EXPORT(0x11A, RtlCompareMemory) {
    const auto* first = static_cast<const std::uint8_t*>(HostPtr(a[0]));
    const auto* second = static_cast<const std::uint8_t*>(HostPtr(a[1]));
    return hulk::rtl::CountEqualBytes(first, second, a[2]);
}

KERNEL_EXPORT(0x11B, RtlCompareMemoryUlong) {"""

def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned RtlCompareMemory {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)

def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    include_count = source.count(INCLUDE_NEW)
    export_count = source.count("KERNEL_EXPORT(0x11A, RtlCompareMemory)")
    if include_count or export_count:
        if include_count == 1 and export_count == 1 and source.count(EXPORT_NEW) == 1:
            return source
        raise ValueError("Partial or conflicting RtlCompareMemory HLE patch")
    source = replace_once(source, INCLUDE_OLD, INCLUDE_NEW, "header include")
    return replace_once(source, EXPORT_OLD, EXPORT_NEW, "ordinal registration")

def patch_sdk(root: Path) -> None:
    source_path = root / SOURCE
    helper_path = root / HEADER_DEST
    helper = HEADER_SOURCE.read_text(encoding="utf-8")
    original = source_path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("RtlCompareMemory patch is not idempotent")
    if helper_path.exists() and helper_path.read_text(encoding="utf-8") != helper:
        raise ValueError("Pinned SDK already contains a different hulk_rtl_compare_memory.h")
    helper_path.write_text(helper, encoding="utf-8", newline="\n")
    source_path.write_text(updated, encoding="utf-8", newline="\n")

def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_rtl_compare_memory.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("USA RtlCompareMemory ordinal 0x011A installed")

if __name__ == "__main__":
    main()
