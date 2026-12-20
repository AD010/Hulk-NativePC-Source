#include "eor_xex_runtime_mode.h"

#include <cassert>
#include <cstdint>
#include <atomic>
#include <chrono>
#include <thread>
#include <memory>
#include <type_traits>

namespace {
template<class Capture>
int32_t RunCapture(Capture&& capture) {
    using Function = std::remove_reference_t<Capture>;
    struct Context { Function* function; };
    Context context{std::addressof(capture)};
    const auto invoke=[](void* opaque)->int32_t {
        auto* state=static_cast<Context*>(opaque);
        return (*state->function)();
    };
    return hulk::eor::xdk::xex_runtime::RunDirectEorSourceCapture(
        invoke,&context);
}
}

int main() {
    using namespace hulk::eor::xdk::xex_runtime;

    DeactivateDirectEor();
    assert(GetMode() == 0);
    assert(!DirectEorSourceCallsActive());
    assert(!NativeEorReplayActive());

    SetMode(kCaptureSourceCalls);
    assert(DirectEorSourceCallsActive());
    assert(!NativeEorReplayActive());

    SetMode(kNativeEorReplay);
    assert(!DirectEorSourceCallsActive());
    assert(NativeEorReplayActive());

    ActivateDirectEor();
    assert(GetMode() == kDirectEorMode);
    assert(DirectEorSourceCallsActive());
    assert(NativeEorReplayActive());

    // Unknown bits are rejected, not silently retained as future modes.
    SetMode(kDirectEorMode | (1u << 31));
    assert(GetMode() == kDirectEorMode);

    // A persistent host-service installation enables the direct route
    // before guest Boot. A rejected per-call dispatch must restore that
    // installed mode instead of silently disabling the renderer.
    ActivateDirectEor();
    const auto unhandled_while_installed=RunCapture([] {
        assert(GetMode()==kDirectEorMode);
        return 1;
    });
    assert(unhandled_while_installed==1 && GetMode()==kDirectEorMode);

    DeactivateDirectEor();
    const auto unhandled=RunCapture([] {
        assert(DirectEorSourceCallsActive() && NativeEorReplayActive());
        return 1; // HULK_XEX_BRIDGE_UNHANDLED
    });
    assert(unhandled==1 && GetMode()==0);

    SetMode(kCaptureSourceCalls);
    const auto rejected=RunCapture([] {
        assert(GetMode()==kDirectEorMode);
        return -3; // capture exception
    });
    assert(rejected==-3 && GetMode()==kCaptureSourceCalls);

    const auto accepted=RunCapture([] {
        assert(GetMode()==kDirectEorMode);
        return 0;
    });
    assert(accepted==0 && GetMode()==kDirectEorMode);

    // A thrown source capture must restore the exact pre-call mode without
    // releasing the ownership mutex between activation and rollback.
    SetMode(kCaptureSourceCalls);
    const auto thrown_partial=RunCapture([]() -> int32_t {
        assert(GetMode()==kDirectEorMode);
        throw 7;
    });
    assert(thrown_partial==-3 && GetMode()==kCaptureSourceCalls);

    DeactivateDirectEor();
    const auto thrown_disabled=RunCapture([]() -> int32_t {
        assert(GetMode()==kDirectEorMode);
        throw 9;
    });
    assert(thrown_disabled==-3 && GetMode()==0);

    ActivateDirectEor();
    const auto thrown_installed=RunCapture([]() -> int32_t {
        assert(GetMode()==kDirectEorMode);
        throw 11;
    });
    assert(thrown_installed==-3 && GetMode()==kDirectEorMode);

    // Two guest callbacks may be concurrent on the PPC runtime. A failed
    // capture must not roll back a successful capture on another thread.
    DeactivateDirectEor();
    std::atomic<bool> first_entered{false};
    std::atomic<bool> release_first{false};
    std::atomic<bool> first_inside{false};
    std::atomic<bool> first_capture_completed{false};
    std::atomic<bool> second_entered{false};
    std::atomic<int> first_result{-99};
    std::atomic<int> second_result{-99};
    std::thread first_thread([&] {
        first_result.store(RunCapture([&] {
            first_inside.store(true,std::memory_order_release);
            first_entered.store(true,std::memory_order_release);
            while(!release_first.load(std::memory_order_acquire))
                std::this_thread::yield();
            first_inside.store(false,std::memory_order_release);
            first_capture_completed.store(true,std::memory_order_release);
            return 1; // unhandled: restore the prior disabled state
        }),std::memory_order_release);
    });
    while(!first_entered.load(std::memory_order_acquire))
        std::this_thread::yield();
    std::thread second_thread([&] {
        second_result.store(RunCapture([&] {
            assert(!first_inside.load(std::memory_order_acquire));
            assert(first_capture_completed.load(std::memory_order_acquire));
            second_entered.store(true,std::memory_order_release);
            return 0; // success: leave direct EoR enabled
        }),std::memory_order_release);
    });
    const auto second_deadline=std::chrono::steady_clock::now()+
        std::chrono::milliseconds(50);
    while(!second_entered.load(std::memory_order_acquire) &&
          std::chrono::steady_clock::now()<second_deadline)
        std::this_thread::yield();
    assert(!second_entered.load(std::memory_order_acquire));
    release_first.store(true,std::memory_order_release);
    first_thread.join();
    second_thread.join();
    assert(first_result.load(std::memory_order_acquire)==1);
    assert(second_result.load(std::memory_order_acquire)==0);
    assert(second_entered.load(std::memory_order_acquire));
    assert(GetMode()==kDirectEorMode);

    DeactivateDirectEor();

    assert(GetMode() == 0);
    return 0;
}
