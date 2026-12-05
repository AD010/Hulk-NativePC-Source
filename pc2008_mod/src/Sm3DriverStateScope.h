#pragma once

namespace hulkpc::sm3 {
// Temporary SM3 commands must reach the driver unchanged, not the
// original-PC enhancement hooks. Scope is per render thread and device.
class DriverStateScope {
    const void* device_;
    const DriverStateScope* previous_;
    inline static thread_local const DriverStateScope* current_=nullptr;
public:
    explicit DriverStateScope(const void* device) noexcept
        :device_(device),previous_(current_){current_=this;}
    ~DriverStateScope() noexcept{current_=previous_;}
    DriverStateScope(const DriverStateScope&)=delete;
    DriverStateScope& operator=(const DriverStateScope&)=delete;
    static bool Active(const void* device) noexcept{
        if(!device)return false;
        for(auto* s=current_;s;s=s->previous_)if(s->device_==device)return true;
        return false;
    }
};
}
