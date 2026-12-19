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
#include "app/app.h"
#include "kernel/exports.h"
namespace kernel {
KERNEL_EXPORT(0x1FF, XAudioGetSpeakerConfig) {
    return kSuccess;
}
}
"""

class XAudioRenderDriverTests(unittest.TestCase):
    def test_installs_five_verified_render_driver_ordinals(self):
        out = patch_source(FIXTURE)
        for signature in (
            "KERNEL_EXPORT(0x1F3, XAudioRegisterRenderDriverClient)",
            "KERNEL_EXPORT(0x1F4, XAudioUnregisterRenderDriverClient)",
            "KERNEL_EXPORT(0x1F5, XAudioSubmitRenderDriverFrame)",
            "KERNEL_EXPORT(0x1F7, XAudioGetVoiceCategoryVolumeChangeMask)",
            "KERNEL_EXPORT(0x1F8, XAudioGetVoiceCategoryVolume)",
        ):
            self.assertEqual(out.count(signature), 1)

    def test_declares_local_be_float_and_hresult_helpers(self):
        out = patch_source(FIXTURE)
        self.assertIn("#include <cstring>", out)
        self.assertIn("constexpr uint32_t kXAudioFailure = 0x80004005u;", out)
        self.assertIn("inline float XAudioGuestFloat(uint32_t address) noexcept", out)
        self.assertIn("const uint32_t bits = R32(address);", out)
        self.assertIn("std::memcpy(&value, &bits, sizeof(value));", out)
        self.assertIn(
            "client.frame[sample * kXAudioFrameChannels + channel] = XAudioGuestFloat(source);",
            out,
        )
        self.assertNotIn("GF(source)", out)
        self.assertNotIn("return kFail;", out)

    def test_upgrades_the_previous_helper_revision_idempotently(self):
        out = patch_source(FIXTURE)
        legacy = out.replace("#include <cstring>\n", "")
        helper = """constexpr uint32_t kXAudioFailure = 0x80004005u;  // HRESULT E_FAIL

inline float XAudioGuestFloat(uint32_t address) noexcept {
    const uint32_t bits = R32(address);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}
"""
        if legacy.count(helper) != 1:
            raise AssertionError("could not construct exact previous XAudio helper fixture")
        legacy = legacy.replace(helper, "", 1)
        legacy = legacy.replace("XAudioGuestFloat(source)", "GF(source)")
        legacy = legacy.replace("kXAudioFailure", "kFail")
        upgraded = patch_source(legacy)
        self.assertEqual(upgraded, out)
        self.assertEqual(upgraded.count("KERNEL_EXPORT(0x1F3, XAudioRegisterRenderDriverClient)"), 1)

    def test_wraps_callback_argument_as_guest_pointer(self):
        out = patch_source(FIXTURE)
        self.assertIn("const uint32_t callback_context_storage = mem::AllocSystem(4u, 4u);", out)
        self.assertIn("W32(callback_context_storage, callback_context);", out)
        self.assertIn("CallGuest(ctx, callback, {callback_context_storage});", out)
        self.assertIn("mem::FreeSystem(callback_context_storage);", out)

    def test_keeps_guest_callback_context_alive_until_callback_returns(self):
        out = patch_source(FIXTURE)
        self.assertIn("++client.callbacks_in_flight;", out)
        self.assertIn("client.retiring = true;", out)
        self.assertIn("client.callbacks_in_flight == 0", out)
        self.assertIn("mem::FreeSystem(retired_context);", out)

    def test_mixes_independent_client_frames_before_one_host_submit(self):
        out = patch_source(FIXTURE)
        self.assertIn("std::array<float, kXAudioFrameFloats> mixed{};", out)
        self.assertIn("mixed[sample] += client.frame[sample];", out)
        self.assertIn("audio::Submit(mixed.data(), kXAudioFrameSamples);", out)
        self.assertNotIn("audio::Submit(frame.data(), kXAudioFrameSamples);", out)

    def test_uses_xenia_six_plane_be_float_frame_abi(self):
        out = patch_source(FIXTURE)
        self.assertIn("kXAudioFrameChannels = 6u", out)
        self.assertIn("kXAudioFrameSamples = 256u", out)
        self.assertIn("client.frame[sample * kXAudioFrameChannels + channel] = XAudioGuestFloat(source);", out)
        self.assertIn("uint64_t(a[1]) + kXAudioFrameBytes > 0x100000000ull", out)
        self.assertIn("XAudioGuestFloat(source)", out)
        self.assertNotIn("GF(source)", out)
        self.assertIn("kXAudioFrameChannels = 6u", out)
        self.assertIn("kXAudioFrameSamples = 256u", out)

    def test_paces_callbacks_when_host_audio_is_unavailable(self):
        out = patch_source(FIXTURE)
        self.assertIn("const bool host = audio::OpenOutput();", out)
        self.assertIn("1000000ull * kXAudioFrameSamples / audio::kOutputRate", out)
        self.assertIn("if (audio::QueuedBuffers() >= kXAudioQueueTarget)", out)

    def test_native_default_volume_contract(self):
        out = patch_source(FIXTURE)
        self.assertIn("W32(a[1], 0u);", out)
        self.assertIn("W32(a[1], 0x3F800000u);", out)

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
