#!/usr/bin/env python3
import sys
import unittest
from pathlib import Path

from patch_sdk_xma_padding import WALK_NEW, patch_sdk, patch_source

FIXTURE = """void XmaDecoder::Impl::Walk(Stream& s, const uint8_t* data) {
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

class XmaPaddingTests(unittest.TestCase):
    def test_uses_frame_terminal_bit_to_continue_walking(self):
        out = patch_source(FIXTURE)
        self.assertIn("bool more = taken == continued;", out)
        self.assertIn("while (more && at < kPacketBits)", out)
        self.assertIn("more = Bit(data, at + length - 1);", out)

    def test_only_retains_the_remainder_when_a_frame_continues(self):
        out = patch_source(FIXTURE)
        self.assertIn("if (more) Keep(s, data, at, kPacketBits - at);", out)
        self.assertNotIn("Keep(s, data, at, kPacketBits - at);", out.replace(
            "if (more) Keep(s, data, at, kPacketBits - at);", ""
        ))

    def test_does_not_retain_packet_padding_after_terminal_frame(self):
        out = patch_source(FIXTURE)
        loop_start = out.index("while (more && at < kPacketBits)")
        keep_guard = out.index("\n    if (more) Keep(s, data, at, kPacketBits - at);", loop_start)
        loop_end = out.rfind("\n    }", loop_start, keep_guard)
        self.assertGreater(loop_end, loop_start, "could not isolate the while-loop closing brace")
        loop = out[loop_start:loop_end]
        self.assertIn("more = Bit(data, at + length - 1);", loop)
        self.assertNotIn("Keep(s, data, at, kPacketBits - at);", loop)
        self.assertIn("if (more) Keep(s, data, at, kPacketBits - at);", out[keep_guard:])

    def test_idempotent_and_rejects_partial_patch(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out), out)
        partial = FIXTURE.replace("while (at < kPacketBits)", "while (more && at < kPacketBits)")
        with self.assertRaises(ValueError):
            patch_source(partial)

    def test_pinned_sdk_patch_is_idempotent(self):
        args = [arg for arg in sys.argv[1:] if not arg.startswith("-") and Path(arg).is_dir()]
        if not args:
            self.skipTest("SDK root not supplied")
        path = Path(args[0]) / "runtime/audio/xma_decoder.cpp"
        patch_sdk(Path(args[0]))
        once = path.read_text(encoding="utf-8")
        patch_sdk(Path(args[0]))
        self.assertEqual(path.read_text(encoding="utf-8"), once)
        self.assertIn(WALK_NEW, once)

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
