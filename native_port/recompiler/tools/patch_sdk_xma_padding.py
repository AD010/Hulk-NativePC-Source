#!/usr/bin/env python3
"""Fix pinned XMA frame walking: the last frame bit distinguishes frames from packet padding."""
from pathlib import Path
import sys

SOURCE = Path("runtime/audio/xma_decoder.cpp")

WALK_OLD = """void XmaDecoder::Impl::Walk(Stream& s, const uint8_t* data) {
    uint32_t continued = ReadBits(data, kContinuedAt, kLengthBits);
    uint32_t taken = std::min(continued, kPacketBits - kHeaderBits);
    uint32_t at = kHeaderBits + taken;
    if (!continued) s.open_bits = 0;
    if (s.open_bits) Keep(s, data, kHeaderBits, taken);
    if (s.open_bits && taken == continued) {
        Decode(s, s.open.data(), 0, s.open_bits);
        s.open_bits = 0;
    }
    while (at < kPacketBits) {
        uint32_t left = kPacketBits - at;
        uint32_t length = left > kLengthBits ? ReadBits(data, at, kLengthBits) : 0;
        if (length <= kLengthBits || length > left) break;
        Decode(s, data, at, length);
        at += length;
    }
    // padding instead when the next packet continues nothing
    Keep(s, data, at, kPacketBits - at);
}
"""

WALK_NEW = """void XmaDecoder::Impl::Walk(Stream& s, const uint8_t* data) {
    uint32_t continued = ReadBits(data, kContinuedAt, kLengthBits);
    uint32_t taken = std::min(continued, kPacketBits - kHeaderBits);
    uint32_t at = kHeaderBits + taken;
    bool more = taken == continued;
    if (!continued) s.open_bits = 0;
    if (s.open_bits) Keep(s, data, kHeaderBits, taken);
    if (s.open_bits && taken == continued) {
        Decode(s, s.open.data(), 0, s.open_bits);
        s.open_bits = 0;
    }
    while (more && at < kPacketBits) {
        uint32_t left = kPacketBits - at;
        uint32_t length = left > kLengthBits ? ReadBits(data, at, kLengthBits) : 0;
        if (length <= kLengthBits || length > left) break;
        Decode(s, data, at, length);
        more = Bit(data, at + length - 1);
        at += length;
    }
    if (more) Keep(s, data, at, kPacketBits - at);
}
"""

def replace_once(source: str, old: str, new: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned XMA frame-walker anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)

def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    signature = "bool more = taken == continued;"
    if signature in source:
        if source.count(signature) == 1 and "more = Bit(data, at + length - 1);" in source and \
           "if (more) Keep(s, data, at, kPacketBits - at);" in source:
            return source
        raise ValueError("Partial or conflicting XMA padding/frame marker fix")
    return replace_once(source, WALK_OLD, WALK_NEW)

def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("XMA padding fix is not idempotent")
    path.write_text(updated, encoding="utf-8", newline="\n")

def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_xma_padding.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("XMA packet padding is no longer parsed or retained as frame data")

if __name__ == "__main__":
    main()
