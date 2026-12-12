#pragma once
#include "xex_guest_runtime_api.h"
#include <condition_variable>
#include <cstdint>
#include <mutex>
namespace hulk::xex6534 {
// A host-service table is an indivisible lifetime unit. The old independent
// atomics could pair a newly installed callback with the previous host_user
// when Install/Disable raced a guest HLE call. Keep the callback snapshot
// stable, and do not let Disable return while a callback still owns it.
class HostServicesState final {
public:
    int32_t Install(const HulkXexHostServicesV1* s) noexcept {
        if(!s || s->struct_size<sizeof(HulkXexHostServicesV1) ||
           s->abi_version!=HULK_XEX_GUEST_BRIDGE_ABI_V1 || !s->source_call)
            return HULK_XEX_BRIDGE_INVALID_ARGUMENT;
        try {
            std::unique_lock<std::mutex> lock(mutex_);
            enabled_=false;
            idle_.wait(lock,[this]{return active_calls_==0u;});
            host_user_=s->host_user;
            source_call_=s->source_call;
            enabled_=true;
            return HULK_XEX_BRIDGE_OK;
        } catch(...) {
            return HULK_XEX_BRIDGE_EXCEPTION;
        }
    }
    void Disable() noexcept {
        try {
            std::unique_lock<std::mutex> lock(mutex_);
            enabled_=false;
            idle_.wait(lock,[this]{return active_calls_==0u;});
            source_call_=nullptr;
            host_user_=nullptr;
        } catch(...) {
            // Keep the table disabled even if the platform synchronization
            // primitive reports an error. Never re-enable a partial table.
            try {
                std::lock_guard<std::mutex> lock(mutex_);
                enabled_=false;
                source_call_=nullptr;
                host_user_=nullptr;
            } catch(...) {}
        }
    }
    bool Enabled() const noexcept {
        try {
            std::lock_guard<std::mutex> lock(mutex_);
            return enabled_ && source_call_;
        } catch(...) { return false; }
    }
    int32_t Dispatch(const HulkXexGuestCallV1* c) const noexcept {
        if(!c || c->struct_size<sizeof(HulkXexGuestCallV1) ||
           c->abi_version!=HULK_XEX_GUEST_BRIDGE_ABI_V1 ||
           !c->guest_function || (c->guest_function&3u) ||
           !c->guest_memory_base ||
           c->guest_memory_size!=HULK_XEX_GUEST_ADDRESS_SPACE_BYTES)
            return HULK_XEX_BRIDGE_INVALID_ARGUMENT;

        HulkXexSourceCallV1 fn=nullptr;
        void* user=nullptr;
        try {
            std::lock_guard<std::mutex> lock(mutex_);
            if(!enabled_ || !source_call_)
                return HULK_XEX_BRIDGE_CAPTURE_DISABLED;
            fn=source_call_;
            user=host_user_;
            ++active_calls_;
        } catch(...) { return HULK_XEX_BRIDGE_EXCEPTION; }

        int32_t result=HULK_XEX_BRIDGE_EXCEPTION;
        try { result=fn(user,c); } catch(...) {}

        try {
            std::lock_guard<std::mutex> lock(mutex_);
            if(active_calls_)--active_calls_;
            if(!active_calls_)idle_.notify_all();
        } catch(...) {
            return HULK_XEX_BRIDGE_EXCEPTION;
        }
        return result;
    }
private:
    mutable std::mutex mutex_;
    mutable std::condition_variable idle_;
    mutable uint32_t active_calls_=0;
    void* host_user_=nullptr;
    HulkXexSourceCallV1 source_call_=nullptr;
    bool enabled_=false;
};
inline HostServicesState g_host_services;
} // namespace hulk::xex6534
