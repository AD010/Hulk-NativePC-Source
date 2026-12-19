#!/usr/bin/env python3
import sys
import unittest
from pathlib import Path

SDK_ARGS = [arg for arg in sys.argv[1:] if not arg.startswith("-") and Path(arg).is_dir()]
SDK_ROOT = Path(SDK_ARGS[0]) if SDK_ARGS else None

from patch_sdk_xma_input_cursor import (
    EXPORTS_NEW, FIELD_NEW, patch_sdk, patch_source,
)

FIXTURE = """#include <mutex>
namespace kernel {
struct Context {
    uint32_t packet = 0;   // in it
};
KERNEL_EXPORT(0x231, XMAIsInputBuffer1Valid) {
    return WithContext(a[0], 0, [](Context& c) { return uint32_t(c.input_valid[1]); });
}

}  // namespace kernel
"""


class XmaInputCursorPatchTests(unittest.TestCase):
    def test_adds_the_two_verified_ordinals_and_26_bit_state(self):
        out = patch_source(FIXTURE)
        self.assertEqual(out.count(FIELD_NEW), 1)
        self.assertEqual(out.count("KERNEL_EXPORT(0x237, XMASetInputBufferReadOffset)"), 1)
        self.assertEqual(out.count("KERNEL_EXPORT(0x238, XMAGetInputBufferReadOffset)"), 1)
        self.assertIn("c->input_read_offset = a[1] & 0x03FFFFFFu;", out)
        self.assertIn("return c ? c->input_read_offset : 0u;", out)
        self.assertIn("std::lock_guard lock(g_lock);", out)

    def test_metadata_accessors_do_not_trigger_decoder_work(self):
        out = patch_source(FIXTURE)
        section = out[out.index("KERNEL_EXPORT(0x237"):out.index("}  // namespace kernel")]
        self.assertNotIn("WithContext", section)
        self.assertNotIn("Run(", section)
        self.assertIn("Context* c = Find(a[0]);", section)

    def test_patch_is_idempotent_and_normalizes_crlf(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out), out)
        self.assertEqual(out.count(EXPORTS_NEW), 1)

    def test_rejects_partial_patch_and_changed_anchors(self):
        partial = FIXTURE.replace(
            "\n}  // namespace kernel\n",
            "\nKERNEL_EXPORT(0x237, XMASetInputBufferReadOffset) {}\n}  // namespace kernel\n",
        )
        with self.assertRaises(ValueError):
            patch_source(partial)
        changed = FIXTURE.replace(
            "uint32_t packet = 0;   // in it",
            "uint32_t packet = 0; // changed",
        )
        with self.assertRaises(ValueError):
            patch_source(changed)

    def test_pinned_sdk_patch_is_idempotent(self):
        if SDK_ROOT is None:
            self.skipTest("SDK root not supplied")
        path = SDK_ROOT / "runtime/audio/xma.cpp"
        patch_sdk(SDK_ROOT)
        once = path.read_text(encoding="utf-8")
        patch_sdk(SDK_ROOT)
        twice = path.read_text(encoding="utf-8")
        self.assertEqual(once, twice)
        self.assertIn("KERNEL_EXPORT(0x237, XMASetInputBufferReadOffset)", once)
        self.assertIn("KERNEL_EXPORT(0x238, XMAGetInputBufferReadOffset)", once)


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
