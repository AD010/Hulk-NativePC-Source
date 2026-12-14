#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>

#include "xex_guest_runtime_api.h"

namespace hulk::eor::xdk::xex_runtime {

// The presence of the XEX host-service table is the explicit ownership
// boundary for the direct guest -> native EoR route. Keep it independent
// of ReX CVar storage so the XEX runtime can eventually run without ReX.
inline constexpr uint32_t kCaptureSourceCalls = 1u << 0;
inline constexpr uint32_t kNativeEorReplay = 1u << 1;
inline constexpr uint32_t kDirectEorMode =
    kCaptureSourceCalls | kNativeEorReplay;

inline std::atomic<uint32_t> g_mode{0};
// Mode ownership must be serialized with temporary source-capture scopes.
// A failed concurrent capture must never roll back another thread's success.
inline std::recursive_mutex g_mode_mutex;

inline void SetMode(uint32_t mode) noexcept {
    std::lock_guard<std::recursive_mutex> lock(g_mode_mutex);
    g_mode.store(mode & kDirectEorMode, std::memory_order_release);
}

inline uint32_t GetMode() noexcept {
    return g_mode.load(std::memory_order_acquire);
}

inline bool DirectEorSourceCallsActive() noexcept {
    return (GetMode() & kCaptureSourceCalls) != 0;
}

inline bool NativeEorReplayActive() noexcept {
    return (GetMode() & kNativeEorReplay) != 0;
}

inline void ActivateDirectEor() noexcept {
    SetMode(kDirectEorMode);
}

inline void DeactivateDirectEor() noexcept {
    SetMode(0);
}

// Activate the direct route only for the duration of a candidate source
// capture. Unsupported or failed calls must not silently take ownership of
// the whole renderer; restore the exact prior mode, not just an active bit.
template<class Capture>
int32_t RunDirectEorSourceCapture(Capture&& capture) noexcept {
    try {
        // Keep the lock held while rolling back an exception. Releasing it
        // before restoring the prior mode would let a concurrent guest call
        // observe a failed capture's temporary renderer ownership.
        std::lock_guard<std::recursive_mutex> lock(g_mode_mutex);
        const uint32_t previous=GetMode();
        ActivateDirectEor();
        try {
            const int32_t result=capture();
            if(result!=HULK_XEX_BRIDGE_OK)SetMode(previous);
            return result;
        } catch(...) {
            SetMode(previous);
            return HULK_XEX_BRIDGE_EXCEPTION;
        }
    } catch(...) {
        // Failure to acquire the host ownership lock cannot have changed
        // the active renderer mode.
        return HULK_XEX_BRIDGE_EXCEPTION;
    }
}

} // namespace hulk::eor::xdk::xex_runtime
