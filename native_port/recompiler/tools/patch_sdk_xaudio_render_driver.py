#!/usr/bin/env python3
"""Install the USA XAudio render-driver imports on the native XAudio2 output path."""
from pathlib import Path
import sys

SOURCE = Path("runtime/kernel/xboxkrnl.cpp")

ALGO_OLD = "#include <algorithm>\n"
ALGO_NEW = "#include <algorithm>\n#include <array>\n#include <cstring>\n"
APP_OLD = '#include "app/app.h"\n#include "kernel/exports.h"\n'
APP_NEW = '#include "app/app.h"\n#include "audio/xaudio2.h"\n#include "kernel/exports.h"\n'

ANCHOR = "KERNEL_EXPORT(0x1FF, XAudioGetSpeakerConfig) {"

HELPERS = r'''namespace {

constexpr uint32_t kXAudioDriverBase = 0x41550000u;
constexpr uint32_t kXAudioClientCount = 8u;
constexpr uint32_t kXAudioFrameChannels = 6u;
constexpr uint32_t kXAudioFrameSamples = 256u;
constexpr uint32_t kXAudioFrameFloats = kXAudioFrameChannels * kXAudioFrameSamples;
constexpr uint32_t kXAudioFrameBytes = kXAudioFrameFloats * sizeof(uint32_t);
constexpr uint32_t kXAudioQueueTarget = 3u;
constexpr uint32_t kXAudioFailure = 0x80004005u;  // HRESULT E_FAIL

inline float XAudioGuestFloat(uint32_t address) noexcept {
    const uint32_t bits = R32(address);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

struct XAudioRenderClient {
    uint32_t callback = 0;
    // Xenia's AudioSystem passes a pointer to a guest DWORD containing the
    // caller's callback argument, not the argument value itself.
    uint32_t callback_context_storage = 0;
    uint32_t callbacks_in_flight = 0;
    bool in_use = false;
    bool retiring = false;
    bool frame_ready = false;
    std::array<float, kXAudioFrameFloats> frame{};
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
    const bool host = audio::OpenOutput();
    auto deadline = std::chrono::steady_clock::now();
    std::array<float, kXAudioFrameFloats> mixed{};

    for (;;) {
        bool active = false;
        {
            std::lock_guard<std::mutex> lock(g_xaudio_render_lock);
            for (const auto& client : g_xaudio_render_clients) {
                active = active || client.in_use;
            }
        }
        if (!active) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            deadline = std::chrono::steady_clock::now();
            continue;
        }

        if (host) {
            if (audio::QueuedBuffers() >= kXAudioQueueTarget) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
        } else {
            // Keep guest audio callbacks paced even when the host has no device.
            deadline += std::chrono::microseconds(
                1000000ull * kXAudioFrameSamples / audio::kOutputRate);
            std::this_thread::sleep_until(deadline);
        }

        // Each client owns an independent source stream. Callbacks must run
        // without the client-table lock because guest code may submit or unregister.
        for (uint32_t i = 0; i < kXAudioClientCount; ++i) {
            uint32_t callback = 0;
            uint32_t callback_context_storage = 0;
            {
                std::lock_guard<std::mutex> lock(g_xaudio_render_lock);
                XAudioRenderClient& client = g_xaudio_render_clients[i];
                if (!client.in_use || !client.callback) continue;
                ++client.callbacks_in_flight;
                callback = client.callback;
                callback_context_storage = client.callback_context_storage;
            }

            CallGuest(ctx, callback, {callback_context_storage});

            uint32_t retired_context = 0;
            {
                std::lock_guard<std::mutex> lock(g_xaudio_render_lock);
                XAudioRenderClient& client = g_xaudio_render_clients[i];
                if (client.callbacks_in_flight) --client.callbacks_in_flight;
                if (!client.in_use && client.retiring &&
                    client.callbacks_in_flight == 0) {
                    retired_context = client.callback_context_storage;
                    client = {};
                }
            }
            if (retired_context) mem::FreeSystem(retired_context);
        }

        // The native output owns one six-channel voice. Mix all registered
        // render-driver clients into one 256-frame quantum instead of queuing
        // one serial host buffer per guest client.
        mixed.fill(0.0f);
        {
            std::lock_guard<std::mutex> lock(g_xaudio_render_lock);
            for (const auto& client : g_xaudio_render_clients) {
                if (!client.in_use || !client.frame_ready) continue;
                for (size_t sample = 0; sample < mixed.size(); ++sample) {
                    mixed[sample] += client.frame[sample];
                }
                const_cast<XAudioRenderClient&>(client).frame_ready = false;
            }
        }
        audio::Submit(mixed.data(), kXAudioFrameSamples);
    }
}

bool EnsureXAudioRenderWorker() {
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

    const uint32_t callback_context_storage = mem::AllocSystem(4u, 4u);
    if (!callback_context_storage) return 0xC000009Au;  // STATUS_INSUFFICIENT_RESOURCES
    W32(callback_context_storage, callback_context);
    EnsureXAudioRenderWorker();

    {
        std::lock_guard<std::mutex> lock(g_xaudio_render_lock);
        for (uint32_t i = 0; i < kXAudioClientCount; ++i) {
            XAudioRenderClient& client = g_xaudio_render_clients[i];
            if (!client.in_use && !client.retiring &&
                client.callbacks_in_flight == 0) {
                client.callback = callback;
                client.callback_context_storage = callback_context_storage;
                client.frame_ready = false;
                client.frame.fill(0.0f);
                client.in_use = true;
                W32(a[1], kXAudioDriverBase | i);
                return kSuccess;
            }
        }
    }
    mem::FreeSystem(callback_context_storage);
    return 0xC000009Au;  // STATUS_INSUFFICIENT_RESOURCES
}

// (driver handle)
KERNEL_EXPORT(0x1F4, XAudioUnregisterRenderDriverClient) {
    uint32_t index = 0;
    if (!XAudioClientIndex(a[0], index)) return kInvalidHandle;

    uint32_t retired_context = 0;
    {
        std::lock_guard<std::mutex> lock(g_xaudio_render_lock);
        XAudioRenderClient& client = g_xaudio_render_clients[index];
        if (!client.in_use) return kInvalidHandle;
        client.in_use = false;
        client.retiring = true;
        client.callback = 0;
        client.frame_ready = false;
        if (client.callbacks_in_flight == 0) {
            retired_context = client.callback_context_storage;
            client = {};
        }
    }
    if (retired_context) mem::FreeSystem(retired_context);
    return kSuccess;
}

// (driver handle, planar BE float frame)
KERNEL_EXPORT(0x1F5, XAudioSubmitRenderDriverFrame) {
    uint32_t index = 0;
    if (!XAudioClientIndex(a[0], index)) return kInvalidHandle;
    if (!a[1] || uint64_t(a[1]) + kXAudioFrameBytes > 0x100000000ull) {
        return kInvalidParameter;
    }
    for (uint32_t offset = 0; offset < kXAudioFrameBytes; offset += 0x1000u) {
        if (!mem::IsCommitted(a[1] + offset)) return kInvalidParameter;
    }
    if (!mem::IsCommitted(a[1] + kXAudioFrameBytes - 4u)) {
        return kInvalidParameter;
    }

    std::lock_guard<std::mutex> lock(g_xaudio_render_lock);
    XAudioRenderClient& client = g_xaudio_render_clients[index];
    if (!client.in_use) return kInvalidHandle;
    if (client.frame_ready) return kXAudioFailure;

    // The guest frame is six consecutive 256-sample BE float planes.
    // The host output expects interleaved FL, FR, C, LFE, BL, BR channels.
    for (uint32_t sample = 0; sample < kXAudioFrameSamples; ++sample) {
        for (uint32_t channel = 0; channel < kXAudioFrameChannels; ++channel) {
            const uint32_t source = a[1] +
                (channel * kXAudioFrameSamples + sample) * 4u;
            client.frame[sample * kXAudioFrameChannels + channel] = XAudioGuestFloat(source);
        }
    }
    client.frame_ready = true;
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
        if not all(count == 1 for count in counts) or source.count(
            "constexpr uint32_t kXAudioDriverBase = 0x41550000u;"
        ) != 1:
            raise ValueError("Partial, duplicate or conflicting XAudio render-driver patch")
        if source.count(HELPERS) == 1 and source.count("GF(source)") == 0 and source.count("return kFail;") == 0:
            return source

        # Upgrade the earlier patch revision in place. The previous version
        # referenced GF (declared only by runtime/xdk/hle.h) and kFail
        # (local to other translation units), neither visible in xboxkrnl.cpp.
        legacy_tail = "constexpr uint32_t kXAudioQueueTarget = 3u;\n\n"
        updated_tail = """constexpr uint32_t kXAudioQueueTarget = 3u;
constexpr uint32_t kXAudioFailure = 0x80004005u;  // HRESULT E_FAIL

inline float XAudioGuestFloat(uint32_t address) noexcept {
    const uint32_t bits = R32(address);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

"""
        legacy = (
            source.count(legacy_tail) == 1
            and source.count("client.frame[sample * kXAudioFrameChannels + channel] = GF(source);") == 1
            and source.count("if (client.frame_ready) return kFail;") == 1
            and source.count("#include <array>\n") == 1
        )
        if not legacy:
            raise ValueError("Partial or conflicting XAudio helper declaration upgrade")
        source = replace_once(source, legacy_tail, updated_tail, "previous-revision result/float helpers")
        source = replace_once(
            source,
            "client.frame[sample * kXAudioFrameChannels + channel] = GF(source);",
            "client.frame[sample * kXAudioFrameChannels + channel] = XAudioGuestFloat(source);",
            "previous-revision BE float conversion",
        )
        source = replace_once(
            source, "if (client.frame_ready) return kFail;",
            "if (client.frame_ready) return kXAudioFailure;",
            "previous-revision HRESULT failure",
        )
        source = replace_once(source, "#include <array>\n",
                              "#include <array>\n#include <cstring>\n",
                              "previous-revision memcpy include")
        if source.count(HELPERS) != 1 or "GF(source)" in source or "return kFail;" in source:
            raise ValueError("XAudio helper upgrade did not produce the complete implementation")
        return source
    source = replace_once(source, ALGO_OLD, ALGO_NEW, "array and memcpy includes")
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
    print("USA XAudio render-driver callback wrapper, per-client mix and native output installed")

if __name__ == "__main__":
    main()
