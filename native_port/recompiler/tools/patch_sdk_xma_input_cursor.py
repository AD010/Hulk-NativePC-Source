#!/usr/bin/env python3
"""Install USA-verified XMA input cursor imports and packet-seek semantics in pinned XEXRecomp."""
from pathlib import Path
import sys

SOURCE = Path("runtime/audio/xma.cpp")

INCLUDE_OLD = '#include <memory>\n'
INCLUDE_NEW = '#include <algorithm>\n#include <memory>\n'

HEADER_OLD = "constexpr uint32_t kPacketBits = kPacketBytes * 8;\n"
HEADER_NEW = HEADER_OLD + "constexpr uint32_t kPacketHeaderBits = 32;\n"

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
    "    c->packet = std::min(R32(init + kInitInputReadOffset) / kPacketBits,\n"
    "                         std::max(c->packets[0], 1u) - 1u);\n"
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

// XMA_CONTEXT_DATA DWORD 2 is a bit offset. The game supplies the packet
// header's first-frame offset plus its 32-bit header; the host decoder seeks
// at packet granularity and drops any split-frame carry at that discontinuity.
KERNEL_EXPORT(0x237, XMASetInputBufferReadOffset) {
    const uint32_t packet = a[1] / kPacketBits;
    return WithContext(a[0], kFail, [&](Context& c) {
        const uint32_t last = std::max(c.packets[c.current], 1u) - 1u;
        c.packet = std::min(packet, last);
        if (c.decoder) c.decoder->Jump();
        return kOk;
    });
}

KERNEL_EXPORT(0x238, XMAGetInputBufferReadOffset) {
    return WithContext(a[0], 0, [](Context& c) {
        return c.packet * kPacketBits + kPacketHeaderBits;
    });
}

}  // namespace kernel
"""

PATCH_MARKERS = (INCLUDE_NEW, HEADER_NEW, INIT_FIELDS_NEW, INIT_ASSIGN_NEW, EXPORTS_NEW)


def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned XMA {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)


def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    counts = [source.count(marker) for marker in PATCH_MARKERS]
    if any(counts):
        if all(count == 1 for count in counts):
            return source
        raise ValueError("A partial or conflicting USA XMA cursor patch already exists")
    source = replace_once(source, INCLUDE_OLD, INCLUDE_NEW, "algorithm include")
    source = replace_once(source, HEADER_OLD, HEADER_NEW, "packet header size")
    source = replace_once(source, INIT_FIELDS_OLD, INIT_FIELDS_NEW, "init input cursor field")
    source = replace_once(source, INIT_ASSIGN_OLD, INIT_ASSIGN_NEW, "initial packet position")
    return replace_once(source, EXPORTS_OLD, EXPORTS_NEW, "packet seek/get exports")


def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("USA XMA cursor patch is not idempotent")
    path.write_text(updated, encoding="utf-8", newline="\n")


def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_xma_input_cursor.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("USA XMA init cursor and packet seek/get imports installed")


if __name__ == "__main__":
    main()
