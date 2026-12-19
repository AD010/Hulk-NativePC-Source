#!/usr/bin/env python3
import sys
import unittest
from pathlib import Path

SDK_ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else None
from patch_sdk_xaudio_render_driver import HELPERS, patch_sdk, patch_source

FIXTURE = """#include <algorithm>
#include <bitset>
#include <chrono>
#include <mutex>
#include <set>
#include <thread>
#include \"app/app.h\"
#include \"kernel/exports.h\"
namespace kernel {
KERNEL_EXPORT(0x1FF, XAudioGetSpeakerConfig) {
    return kSuccess;
}
}
"""

class XAudioRenderDriverTests(unittest.TestCase):
    def test_installs_five_exact_import_ordinals(self):
        out = patch_source(FIXTURE)
        for signature in (
            "KERNEL_EXPORT(0x1F3, XAudioRegisterRenderDriverClient)",
            "KERNEL_EXPORT(0x1F4, XAudioUnregisterRenderDriverClient)",
            "KERNEL_EXPORT(0x1F5, XAudioSubmitRenderDriverFrame)",
            "KERNEL_EXPORT(0x1F7, XAudioGetVoiceCategoryVolumeChangeMask)",
            "KERNEL_EXPORT(0x1F8, XAudioGetVoiceCategoryVolume)",
        ):
            self.assertEqual(out.count(signature), 1)

    def test_registers_callback_pair_and_uses_native_host_output(self):
        out = patch_source(FIXTURE)
        self.assertIn("const uint32_t callback = R32(a[0]);", out)
        self.assertIn("const uint32_t callback_context = R32(a[0] + 4u);", out)
        self.assertIn("kXAudioDriverBase | i", out)
        self.assertIn("audio::OpenOutput()", out)
        self.assertIn('StartHostThread("XAudio render driver", XAudioRenderWorker)', out)
        self.assertIn("CallGuest(ctx, client.callback, {client.callback_context});", out)

    def test_submit_converts_six_planar_big_endian_float_channels(self):
        out = patch_source(FIXTURE)
        self.assertIn("channel * kXAudioFrameSamples + sample", out)
        self.assertIn("frame[sample * kXAudioFrameChannels + channel] = GF(source);", out)
        self.assertIn("audio::Submit(frame.data(), kXAudioFrameSamples);", out)

    def test_volume_category_defaults_match_xaudio(self):
        out = patch_source(FIXTURE)
        self.assertIn("W32(a[1], 0u);", out)
        self.assertIn("W32(a[1], 0x3F800000u);", out)

    def test_pins_guest_frame_extent_and_client_handles(self):
        out = patch_source(FIXTURE)
        self.assertIn("0x41550000u", out)
        self.assertIn("kXAudioFrameChannels = 6u", out)
        self.assertIn("kXAudioFrameSamples = 256u", out)
        self.assertIn("mem::IsCommitted(a[1] + kXAudioFrameBytes - 4u)", out)
        self.assertIn("STATUS_INSUFFICIENT_RESOURCES", out)

    def test_patch_is_idempotent_and_rejects_partial_sources(self):
        out = patch_source(FIXTURE.replace("\n", "\r\n"))
        self.assertNotIn("\r", out)
        self.assertEqual(patch_source(out), out)
        partial = FIXTURE.replace(
            "KERNEL_EXPORT(0x1FF, XAudioGetSpeakerConfig)",
            "KERNEL_EXPORT(0x1F3, XAudioRegisterRenderDriverClient) {}\n"
            "KERNEL_EXPORT(0x1FF, XAudioGetSpeakerConfig)")
        with self.assertRaises(ValueError):
            patch_source(partial)
        with self.assertRaises(ValueError):
            patch_source("KERNEL_EXPORT(0x1FF, XAudioGetSpeakerConfig) {}\n")

    def test_pinned_sdk_patch_is_idempotent(self):
        if SDK_ROOT is None:
            self.skipTest("SDK root not supplied")
        path = SDK_ROOT / "runtime/kernel/xboxkrnl.cpp"
        patch_sdk(SDK_ROOT)
        once = path.read_text(encoding="utf-8")
        patch_sdk(SDK_ROOT)
        self.assertEqual(path.read_text(encoding="utf-8"), once)
        self.assertIn(HELPERS, once)
        self.assertIn("KERNEL_EXPORT(0x1F3, XAudioRegisterRenderDriverClient)", once)

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
