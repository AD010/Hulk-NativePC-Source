#pragma once

#include <atomic>
#include <cstdint>

namespace hulk::eor::xdk::xex_runtime {

// The presence of the XEX host-service table is the explicit ownership
// boundary for the direct guest -> native EoR route. Keep it independent
// of ReX CVar storage so the XEX runtime can eventually run without ReX.
inline constexpr uint32_t kCaptureSourceCalls = 1u << 0;
inline constexpr uint32_t kNativeEorReplay = 1u << 1;
inline constexpr uint32_t kDirectEorMode =
    kCaptureSourceCalls | kNativeEorReplay;

inline std::atomic<uint32_t> g_mode{0};

inline void SetMode(uint32_t mode) noexcept {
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

} // namespace hulk::eor::xdk::xex_runtime
