#!/usr/bin/env python3
"""Install the USA XAudio render-driver imports on the native XAudio2 output path."""
from pathlib import Path
import sys

SOURCE = Path("runtime/kernel/xboxkrnl.cpp")

ALGO_OLD = "#include <algorithm>\n"
ALGO_NEW = "#include <algorithm>\n#include <array>\n"
APP_OLD = '#include "app/app.h"\n#include "kernel/exports.h"\n'
APP_NEW = '#include "app/app.h"\n#include "audio/xaudio2.h"\n#include "kernel/exports.h"\n'

ANCHOR = "KERNEL_EXPORT(0x1FF, XAudioGetSpeakerConfig) {"

HELPERS = r'''namespace {

// XAudio's render-driver ABI gives the title a client token in the 0x4155xxxx
// range. Xenia's source ABI confirms an eight-client table, callback(context)
// pacing, and planar big-endian float frames (6 channels x 256 samples).
constexpr uint32_t kXAudioDriverBase = 0x41550000u;
constexpr uint32_t kXAudioClientCount = 8u;
constexpr uint32_t kXAudioFrameChannels = 6u;
constexpr uint32_t kXAudioFrameSamples = 256u;
constexpr uint32_t kXAudioFrameBytes =
    kXAudioFrameChannels * kXAudioFrameSamples * sizeof(uint32_t);

struct XAudioRenderClient {
    uint32_t callback = 0;
    uint32_t callback_context = 0;
    bool in_use = false;
};

std::array<XAudioRenderClient, kXAudioClientCount> g_xaudio_render_clients{};
std::mutex g_xaudio_render_lock;
std::once_flag g_xaudio_render_worker_once;

bool XAudioClientIndex(uint32_t handle, uint32_t& index) noexcept {
    if ((handle & 0xFFFF0000u) != kXAudioDriverBase) return false;
    index = handle & 0xFFFFu;
    return index < kXAudioClientCount;
}

void XAudioRenderWorker(PPCContext& ctx) {
    for (;;) {
        std::array<XAudioRenderClient, kXAudioClientCount> clients{};
        bool active = false;
        {
            std::lock_guard<std::mutex> lock(g_xaudio_render_lock);
            clients = g_xaudio_render_clients;
            for (const auto& client : clients) active = active || client.in_use;
        }
        if (!active) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }

        // Keep a short host queue; each callback submits one 256-frame block.
        // The XAudio2 voice callback in the host backend drains it asynchronously.
        if (audio::QueuedBuffers() >= 3u) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }

        for (const auto& client : clients) {
            if (client.in_use && client.callback) {
                CallGuest(ctx, client.callback, {client.callback_context});
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

bool EnsureXAudioRenderWorker() {
    if (!audio::OpenOutput()) return false;
    std::call_once(g_xaudio_render_worker_once, [] {
        StartHostThread("XAudio render driver", XAudioRenderWorker);
    });
    return true;
}

}  // namespace

// (callback/context pair, driver handle out)
KERNEL_EXPORT(0x1F3, XAudioRegisterRenderDriverClient) {
    if (!a[0] || !a[1] || !mem::IsCommitted(a[0]) ||
        !mem::IsCommitted(a[0] + 4u) || !mem::IsCommitted(a[1])) {
        return kInvalidParameter;
    }
    const uint32_t callback = R32(a[0]);
    const uint32_t callback_context = R32(a[0] + 4u);
    if (!callback) return kInvalidParameter;
    if (!EnsureXAudioRenderWorker()) return kFail;

    std::lock_guard<std::mutex> lock(g_xaudio_render_lock);
    for (uint32_t i = 0; i < kXAudioClientCount; ++i) {
        if (!g_xaudio_render_clients[i].in_use) {
            g_xaudio_render_clients[i] = {callback, callback_context, true};
            W32(a[1], kXAudioDriverBase | i);
            return kSuccess;
        }
    }
    return 0xC000009Au;  // STATUS_INSUFFICIENT_RESOURCES
}

// (driver handle)
KERNEL_EXPORT(0x1F4, XAudioUnregisterRenderDriverClient) {
    uint32_t index = 0;
    if (!XAudioClientIndex(a[0], index)) return kInvalidHandle;
    std::lock_guard<std::mutex> lock(g_xaudio_render_lock);
    if (!g_xaudio_render_clients[index].in_use) return kInvalidHandle;
    g_xaudio_render_clients[index] = {};
    return kSuccess;
}

// (driver handle, planar BE float frame)
KERNEL_EXPORT(0x1F5, XAudioSubmitRenderDriverFrame) {
    uint32_t index = 0;
    if (!XAudioClientIndex(a[0], index)) return kInvalidHandle;
    {
        std::lock_guard<std::mutex> lock(g_xaudio_render_lock);
        if (!g_xaudio_render_clients[index].in_use) return kInvalidHandle;
    }
    if (!a[1] || !mem::IsCommitted(a[1]) ||
        !mem::IsCommitted(a[1] + kXAudioFrameBytes - 4u)) {
        return kInvalidParameter;
    }

    // The guest callback writes six consecutive 256-sample BE float planes.
    // Native Submit expects interleaved FL, FR, C, LFE, BL, BR floats.
    std::array<float, kXAudioFrameChannels * kXAudioFrameSamples> frame{};
    for (uint32_t sample = 0; sample < kXAudioFrameSamples; ++sample) {
        for (uint32_t channel = 0; channel < kXAudioFrameChannels; ++channel) {
            const uint32_t source = a[1] +
                (channel * kXAudioFrameSamples + sample) * 4u;
            frame[sample * kXAudioFrameChannels + channel] = GF(source);
        }
    }
    audio::Submit(frame.data(), kXAudioFrameSamples);
    return kSuccess;
}

// (driver handle, changed-volume mask out): no categories changed by the PC mixer.
KERNEL_EXPORT(0x1F7, XAudioGetVoiceCategoryVolumeChangeMask) {
    uint32_t index = 0;
    if (!XAudioClientIndex(a[0], index)) return kInvalidHandle;
    if (!a[1] || !mem::IsCommitted(a[1])) return kInvalidParameter;
    W32(a[1], 0u);
    return kSuccess;
}

// (category, volume out): the XAudio default linear gain is 1.0.
KERNEL_EXPORT(0x1F8, XAudioGetVoiceCategoryVolume) {
    if (!a[1] || !mem::IsCommitted(a[1])) return kInvalidParameter;
    W32(a[1], 0x3F800000u);
    return kSuccess;
}

'''

def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned XAudio {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)

def patch_source(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    signatures = (
        "KERNEL_EXPORT(0x1F3, XAudioRegisterRenderDriverClient)",
        "KERNEL_EXPORT(0x1F4, XAudioUnregisterRenderDriverClient)",
        "KERNEL_EXPORT(0x1F5, XAudioSubmitRenderDriverFrame)",
        "KERNEL_EXPORT(0x1F7, XAudioGetVoiceCategoryVolumeChangeMask)",
        "KERNEL_EXPORT(0x1F8, XAudioGetVoiceCategoryVolume)",
    )
    counts = [source.count(x) for x in signatures]
    if any(counts):
        if all(count == 1 for count in counts) and source.count(HELPERS) == 1:
            return source
        raise ValueError("Partial, duplicate or conflicting XAudio render-driver patch")
    source = replace_once(source, ALGO_OLD, ALGO_NEW, "array include")
    source = replace_once(source, APP_OLD, APP_NEW, "native output include")
    return replace_once(source, ANCHOR, HELPERS + ANCHOR, "speaker-config insertion")

def patch_sdk(root: Path) -> None:
    path = root / SOURCE
    original = path.read_text(encoding="utf-8")
    updated = patch_source(original)
    if patch_source(updated) != updated:
        raise ValueError("XAudio render-driver patch is not idempotent")
    path.write_text(updated, encoding="utf-8", newline="\n")

def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_xaudio_render_driver.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("USA XAudio render-driver callbacks and planar float submit route installed")

if __name__ == "__main__":
    main()
