#!/usr/bin/env python3
"""Install USA-verified XMA input cursor imports and initial state in pinned XEXRecomp."""
from pathlib import Path
import sys

SOURCE = Path("runtime/audio/xma.cpp")

FIELD_OLD = "    uint32_t packet = 0;   // in it\n"
FIELD_NEW = FIELD_OLD + "    uint32_t input_read_offset = 0;  // XMA_CONTEXT_DATA DWORD 2, in bits\n"

INIT_FIELDS_OLD = (
    "constexpr uint32_t kInitInput1Packets = 0x0C;\n"
    "constexpr uint32_t kInitOutput = 0x14;\n"
)
INIT_FIELDS_NEW = (
    "constexpr uint32_t kInitInput1Packets = 0x0C;\n"
    "constexpr uint32_t kInitInputReadOffset = 0x10;\n"
    "constexpr uint32_t kInitOutput = 0x14;\n"
)

INIT_ASSIGN_OLD = (
    "    c->packets[1] = R32(init + kInitInput1Packets);\n"
    "    c->output = Virtual(R32(init + kInitOutput));\n"
)
INIT_ASSIGN_NEW = (
    "    c->packets[1] = R32(init + kInitInput1Packets);\n"
    "    c->input_read_offset = R32(init + kInitInputReadOffset) & 0x03FFFFFFu;\n"
    "    c->output = Virtual(R32(init + kInitOutput));\n"
)

EXPORTS_OLD = """KERNEL_EXPORT(0x231, XMAIsInputBuffer1Valid) {
    return WithContext(a[0], 0, [](Context& c) { return uint32_t(c.input_valid[1]); });
}

}  // namespace kernel
"""

EXPORTS_NEW = """KERNEL_EXPORT(0x231, XMAIsInputBuffer1Valid) {
    return WithContext(a[0], 0, [](Context& c) { return uint32_t(c.input_valid[1]); });
}

// XMA_CONTEXT_DATA DWORD 2 stores the input read cursor in bits [0, 25].
// The USA title initializes it to 0x20, the first data bit after the
// 32-bit XMA packet header. Keep these metadata calls separate from Run().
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

PATCH_MARKERS = (FIELD_NEW, INIT_FIELDS_NEW, INIT_ASSIGN_NEW, EXPORTS_NEW)


def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned XMA {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)


def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    marker_counts = [source.count(marker) for marker in PATCH_MARKERS]
    if any(marker_counts):
        if all(count == 1 for count in marker_counts):
            return source
        raise ValueError("A partial or conflicting XMA input-cursor patch already exists")
    source = replace_once(source, INIT_FIELDS_OLD, INIT_FIELDS_NEW,
                          "XMA_CONTEXT_INIT DWORD 2 offset")
    source = replace_once(source, INIT_ASSIGN_OLD, INIT_ASSIGN_NEW,
                          "initial read-cursor load")
    source = replace_once(source, FIELD_OLD, FIELD_NEW, "context input cursor")
    source = replace_once(source, EXPORTS_OLD, EXPORTS_NEW, "input cursor exports")
    return source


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
    print("Hulk USA XMA input-read cursor imports and initialization installed")


if __name__ == "__main__":
    main()
