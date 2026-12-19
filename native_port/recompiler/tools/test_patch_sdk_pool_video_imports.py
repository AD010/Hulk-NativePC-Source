#!/usr/bin/env python3
import sys
import unittest
from pathlib import Path

SDK_ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else None
from patch_sdk_pool_video_imports import EXPORTS, patch_sdk, patch_source

FIXTURE = """#include <algorithm>
#include <bitset>
#include <chrono>
#include <mutex>
#include <set>
#include <thread>
#include "app/app.h"
#include "kernel/exports.h"
namespace kernel {
KERNEL_EXPORT(0x1FF, XAudioGetSpeakerConfig) {
    return kSuccess;
}
}
"""

class PoolVideoImportTests(unittest.TestCase):
    def test_adds_exact_missing_ordinals(self):
        out = patch_source(FIXTURE)
        for signature in (
            "KERNEL_EXPORT(0x0A, ExAllocatePoolWithTag)",
            "KERNEL_EXPORT(0x0F, ExFreePool)",
            "KERNEL_EXPORT(0x1D8, VdSetSystemCommandBuffer)",
        ):
            self.assertEqual(out.count(signature), 1)

    def test_pool_allocation_uses_bounded_system_allocator(self):
        out = patch_source(FIXTURE)
        self.assertIn("mem::AllocSystem(adjusted, alignment)", out)
        self.assertIn("size < kPoolPage", out)
        self.assertIn("size + kPoolPage - 1u", out)
        self.assertIn("mem::FreeSystem(a[0]);", out)

    def test_legacy_gpu_command_buffer_is_noop_for_native_vulkan(self):
        out = patch_source(FIXTURE)
        self.assertIn("KERNEL_EXPORT(0x1D8, VdSetSystemCommandBuffer) { return 0; }", out)
        self.assertIn("not consumed by the native Vulkan renderer", out)

    def test_patch_is_idempotent_and_rejects_partial_sources(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out), out)
        partial = FIXTURE.replace(
            "KERNEL_EXPORT(0x1FF, XAudioGetSpeakerConfig)",
            "KERNEL_EXPORT(0x0A, ExAllocatePoolWithTag) {}\n"
            "KERNEL_EXPORT(0x1FF, XAudioGetSpeakerConfig)")
        with self.assertRaises(ValueError):
            patch_source(partial)
        # A truncated export declaration is not a valid insertion anchor.
        # A complete XAudioGetSpeakerConfig definition is intentionally a
        # valid minimal fixture, so test the genuinely incomplete form here.
        with self.assertRaises(ValueError):
            patch_source("KERNEL_EXPORT(0x1FF, XAudioGetSpeakerConfig)\n")

    def test_pinned_sdk_patch_is_idempotent(self):
        if SDK_ROOT is None:
            self.skipTest("SDK root not supplied")
        path = SDK_ROOT / "runtime/kernel/xboxkrnl.cpp"
        patch_sdk(SDK_ROOT)
        once = path.read_text(encoding="utf-8")
        patch_sdk(SDK_ROOT)
        self.assertEqual(path.read_text(encoding="utf-8"), once)
        self.assertIn(EXPORTS, once)
        self.assertIn("KERNEL_EXPORT(0x0A, ExAllocatePoolWithTag)", once)

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
