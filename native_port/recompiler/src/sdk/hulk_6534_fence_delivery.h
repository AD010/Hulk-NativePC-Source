#pragma once
#include <atomic>
#include <cstdint>

namespace hulk::xex6534 {
// Single renderer owner, FIFO submission order. Failure is sticky: a
// subsequent marker cannot certify the prefix containing a failed one.
class FenceDelivery {
    std::atomic<bool> failed_{false};
public:
    bool Failed() const noexcept { return failed_.load(std::memory_order_acquire); }
    template<class Wait, class Publish>
    bool Deliver(Wait&& wait, Publish&& publish) {
        if (Failed()) return false;
        if (!wait()) {
            failed_.store(true, std::memory_order_release);
            return false;
        }
        publish();
        return true;
    }
};
}
