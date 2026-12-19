#!/usr/bin/env python3
import sys
import unittest
from pathlib import Path

from patch_sdk_xma_input_cursor import (
    EXPORTS_NEW, HEADER_NEW, INCLUDE_NEW, INIT_ASSIGN_NEW, INIT_FIELDS_NEW,
    patch_sdk, patch_source,
)

FIXTURE = """#include <memory>
namespace kernel {
constexpr uint32_t kPacketBits = kPacketBytes * 8;
constexpr uint32_t kInitInput1Packets = 0x0C;
constexpr uint32_t kInitOutput = 0x14;
struct Decoder { void Jump(); };
struct Context {
    uint32_t packets[2] = {};
    uint32_t current = 0;
    uint32_t packet = 0;
    std::unique_ptr<Decoder> decoder;
};
KERNEL_EXPORT(0x225, XMAInitializeContext) {
    uint32_t init = a[1];
    *c = Context{};
    c->packets[1] = R32(init + kInitInput1Packets);
    c->output = Virtual(R32(init + kInitOutput));
    return kOk;
}
KERNEL_EXPORT(0x231, XMAIsInputBuffer1Valid) {
    return WithContext(a[0], 0, [](Context& c) { return uint32_t(c.input_valid[1]); });
}

}  // namespace kernel
"""


class XmaInputCursorPatchTests(unittest.TestCase):
    def test_adds_header_size_init_field_and_packet_seek_exports(self):
        out = patch_source(FIXTURE)
        for marker in (INCLUDE_NEW, HEADER_NEW, INIT_FIELDS_NEW, INIT_ASSIGN_NEW, EXPORTS_NEW):
            self.assertEqual(out.count(marker), 1)
        self.assertIn("constexpr uint32_t kInitInputReadOffset = 0x10;", out)
        self.assertIn("c->packet = std::min(R32(init + kInitInputReadOffset) / kPacketBits,", out)

    def test_init_cursor_selects_packet_after_context_reset(self):
        out = patch_source(FIXTURE)
        reset = out.index("*c = Context{};")
        cursor = out.index("c->packet = std::min(R32(init + kInitInputReadOffset)")
        output = out.index("c->output = Virtual(R32(init + kInitOutput));")
        self.assertLess(reset, cursor)
        self.assertLess(cursor, output)
        self.assertIn("std::max(c->packets[0], 1u) - 1u", out)

    def test_setter_moves_packet_cursor_and_discards_split_frame_state(self):
        out = patch_source(FIXTURE)
        body = out[out.index("KERNEL_EXPORT(0x237"):out.index("KERNEL_EXPORT(0x238")]
        self.assertIn("const uint32_t packet = a[1] / kPacketBits;", body)
        self.assertIn("const uint32_t last = std::max(c.packets[c.current], 1u) - 1u;", body)
        self.assertIn("c.packet = std::min(packet, last);", body)
        self.assertIn("if (c.decoder) c.decoder->Jump();", body)

    def test_getter_returns_next_unread_packet_with_header_bits(self):
        out = patch_source(FIXTURE)
        body = out[out.index("KERNEL_EXPORT(0x238"):]
        self.assertIn("c.packet * kPacketBits + kPacketHeaderBits", body)
        self.assertIn("WithContext(a[0], 0", body)

    def test_patch_is_idempotent_and_normalizes_crlf(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out), out)

    def test_partial_or_drifted_patch_is_rejected(self):
        partial = FIXTURE.replace(
            "\n}  // namespace kernel\n",
            "\nKERNEL_EXPORT(0x237, XMASetInputBufferReadOffset) {}\n}  // namespace kernel\n",
        )
        with self.assertRaises(ValueError):
            patch_source(partial)
        changed = FIXTURE.replace("uint32_t packet = 0;", "uint32_t packet = 1;")
        with self.assertRaises(ValueError):
            patch_source(changed)

    def test_pinned_sdk_source_integration_and_idempotency(self):
        args = [arg for arg in sys.argv[1:] if not arg.startswith("-") and Path(arg).is_dir()]
        if not args:
            self.skipTest("SDK root not supplied")
        root = Path(args[0])
        path = root / "runtime/audio/xma.cpp"
        patch_sdk(root)
        once = path.read_text(encoding="utf-8")
        patch_sdk(root)
        self.assertEqual(path.read_text(encoding="utf-8"), once)
        for token in ("kInitInputReadOffset = 0x10", "c->packet = std::min(",
                      "KERNEL_EXPORT(0x237, XMASetInputBufferReadOffset)",
                      "c->decoder->Jump()", "KERNEL_EXPORT(0x238, XMAGetInputBufferReadOffset)",
                      "c.packet * kPacketBits + kPacketHeaderBits"):
            self.assertIn(token, once)


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
