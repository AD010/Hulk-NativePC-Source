#!/usr/bin/env python3
import sys
import unittest
from pathlib import Path

from patch_sdk_xma_input_cursor import (
    EXPORTS_NEW, FIELD_NEW, INIT_ASSIGN_NEW, INIT_FIELDS_NEW,
    patch_sdk, patch_source,
)

FIXTURE = """#include <mutex>
namespace kernel {
constexpr uint32_t kInitInput1Packets = 0x0C;
constexpr uint32_t kInitOutput = 0x14;
struct Context {
    uint32_t packet = 0;   // in it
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
    def test_adds_26_bit_host_state_and_both_imports(self):
        out = patch_source(FIXTURE)
        self.assertEqual(out.count(FIELD_NEW), 1)
        self.assertEqual(out.count(INIT_FIELDS_NEW), 1)
        self.assertEqual(out.count(INIT_ASSIGN_NEW), 1)
        self.assertEqual(out.count("KERNEL_EXPORT(0x237, XMASetInputBufferReadOffset)"), 1)
        self.assertEqual(out.count("KERNEL_EXPORT(0x238, XMAGetInputBufferReadOffset)"), 1)
        self.assertIn("constexpr uint32_t kInitInputReadOffset = 0x10;", out)
        self.assertIn("c->input_read_offset = R32(init + kInitInputReadOffset) & 0x03FFFFFFu;", out)

    def test_initial_cursor_is_loaded_after_context_reset(self):
        out = patch_source(FIXTURE)
        self.assertLess(out.index("*c = Context{};"),
                        out.index("c->input_read_offset = R32(init + kInitInputReadOffset)"))
        self.assertLess(out.index("c->input_read_offset = R32(init + kInitInputReadOffset)"),
                        out.index("c->output = Virtual(R32(init + kInitOutput));"))

    def test_accessors_do_not_trigger_decoder_run(self):
        out = patch_source(FIXTURE)
        section = out[out.index("KERNEL_EXPORT(0x237"):out.index("}  // namespace kernel")]
        self.assertNotIn("WithContext", section)
        self.assertNotIn("Run(", section)
        self.assertIn("std::lock_guard lock(g_lock);", section)

    def test_patch_is_idempotent_and_normalizes_crlf(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out), out)
        for marker in (FIELD_NEW, INIT_FIELDS_NEW, INIT_ASSIGN_NEW, EXPORTS_NEW):
            self.assertEqual(out.count(marker), 1)

    def test_partial_or_drifted_patch_is_rejected(self):
        partial = FIXTURE.replace(
            "\n}  // namespace kernel\n",
            "\nKERNEL_EXPORT(0x237, XMASetInputBufferReadOffset) {}\n}  // namespace kernel\n",
        )
        with self.assertRaises(ValueError):
            patch_source(partial)
        changed = FIXTURE.replace("uint32_t packet = 0;   // in it",
                                  "uint32_t packet = 0; // changed")
        with self.assertRaises(ValueError):
            patch_source(changed)

    def test_pinned_sdk_source_integration_and_idempotency(self):
        sdk_args = [arg for arg in sys.argv[1:] if not arg.startswith("-") and Path(arg).is_dir()]
        if not sdk_args:
            self.skipTest("SDK root not supplied")
        root = Path(sdk_args[0])
        path = root / "runtime/audio/xma.cpp"
        patch_sdk(root)
        once = path.read_text(encoding="utf-8")
        patch_sdk(root)
        twice = path.read_text(encoding="utf-8")
        self.assertEqual(once, twice)
        self.assertIn("kInitInputReadOffset = 0x10", once)
        self.assertIn("c->input_read_offset = R32(init + kInitInputReadOffset)", once)
        self.assertIn("KERNEL_EXPORT(0x237, XMASetInputBufferReadOffset)", once)
        self.assertIn("KERNEL_EXPORT(0x238, XMAGetInputBufferReadOffset)", once)


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
