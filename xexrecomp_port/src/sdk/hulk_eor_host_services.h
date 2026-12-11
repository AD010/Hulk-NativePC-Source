#pragma once
#include "xex_guest_runtime_api.h"
#include <atomic>
#include <cstdint>
namespace hulk::xex6534 {
class HostServicesState final {
public:
    int32_t Install(const HulkXexHostServicesV1* s) noexcept {
        if(!s || s->struct_size<sizeof(HulkXexHostServicesV1) ||
           s->abi_version!=HULK_XEX_GUEST_BRIDGE_ABI_V1 || !s->source_call)
            return HULK_XEX_BRIDGE_INVALID_ARGUMENT;
        enabled_.store(false,std::memory_order_release);
        host_user_.store(s->host_user,std::memory_order_relaxed);
        source_call_.store(s->source_call,std::memory_order_release);
        enabled_.store(true,std::memory_order_release);
        return HULK_XEX_BRIDGE_OK;
    }
    void Disable() noexcept {
        enabled_.store(false,std::memory_order_release);
        source_call_.store(nullptr,std::memory_order_release);
        host_user_.store(nullptr,std::memory_order_relaxed);
    }
    bool Enabled() const noexcept { return enabled_.load(std::memory_order_acquire); }
    int32_t Dispatch(const HulkXexGuestCallV1* c) const noexcept {
        if(!c || c->struct_size<sizeof(HulkXexGuestCallV1) ||
           c->abi_version!=HULK_XEX_GUEST_BRIDGE_ABI_V1 ||
           !c->guest_function || (c->guest_function&3u) ||
           !c->guest_memory_base ||
           c->guest_memory_size!=HULK_XEX_GUEST_ADDRESS_SPACE_BYTES)
            return HULK_XEX_BRIDGE_INVALID_ARGUMENT;
        if(!enabled_.load(std::memory_order_acquire))
            return HULK_XEX_BRIDGE_CAPTURE_DISABLED;
        const auto fn=source_call_.load(std::memory_order_acquire);
        if(!fn)return HULK_XEX_BRIDGE_CAPTURE_DISABLED;
        return fn(host_user_.load(std::memory_order_relaxed),c);
    }
private:
    std::atomic<void*> host_user_{nullptr};
    std::atomic<HulkXexSourceCallV1> source_call_{nullptr};
    std::atomic<bool> enabled_{false};
};
inline HostServicesState g_host_services;
} // namespace hulk::xex6534
