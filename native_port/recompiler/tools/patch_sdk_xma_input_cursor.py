#!/usr/bin/env python3
"""Install the source-verified XMA input cursor imports in the pinned XEXRecomp host HLE."""
from pathlib import Path
import sys

SOURCE = Path("runtime/audio/xma.cpp")
FIELD_OLD = "    uint32_t packet = 0;   // in it\n"
FIELD_NEW = FIELD_OLD + "    uint32_t input_read_offset = 0;  // XMA_CONTEXT_DATA DWORD 2, in bits\n"

EXPORTS_OLD = """KERNEL_EXPORT(0x231, XMAIsInputBuffer1Valid) {
    return WithContext(a[0], 0, [](Context& c) { return uint32_t(c.input_valid[1]); });
}

}  // namespace kernel
"""

EXPORTS_NEW = """KERNEL_EXPORT(0x231, XMAIsInputBuffer1Valid) {
    return WithContext(a[0], 0, [](Context& c) { return uint32_t(c.input_valid[1]); });
}

// XMA_CONTEXT_DATA DWORD 2 stores the input read cursor in bits [0, 25].
// Xenia's ABI implementation reads/writes this field directly; keep the
// cursor independent from the host decoder's packet queue and do not trigger
// an implicit decode from these metadata accessors.
KERNEL_EXPORT(0x237, XMASetInputBufferReadOffset) {
    std::lock_guard lock(g_lock);
    Context* c = Find(a[0]);
    if (!c) return kFail;
    c->input_read_offset = a[1] & 0x03FFFFFFu;
    return kOk;
}

KERNEL_EXPORT(0x238, XMAGetInputBufferReadOffset) {
    std::lock_guard lock(g_lock);
    Context* c = Find(a[0]);
    return c ? c->input_read_offset : 0u;
}

}  // namespace kernel
"""


def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned XMA {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)


def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    if "KERNEL_EXPORT(0x237, XMASetInputBufferReadOffset)" in source or \
       "KERNEL_EXPORT(0x238, XMAGetInputBufferReadOffset)" in source:
        if source.count(FIELD_NEW) == 1 and source.count(EXPORTS_NEW) == 1:
            return source
        raise ValueError("A partial or conflicting XMA input-cursor patch already exists")
    source = replace_once(source, FIELD_OLD, FIELD_NEW, "context input cursor")
    return replace_once(source, EXPORTS_OLD, EXPORTS_NEW, "input cursor exports")


def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("XMA input-cursor patch is not idempotent")
    path.write_text(updated, encoding="utf-8", newline="\n")


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_xma_input_cursor.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("Hulk USA XMA input-read cursor imports installed")


if __name__ == "__main__":
    main()
