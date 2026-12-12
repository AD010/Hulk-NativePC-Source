#include "eor_xex_runtime_mode.h"

#include <cassert>
#include <cstdint>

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

    DeactivateDirectEor();
    const auto unhandled=RunDirectEorSourceCapture([] {
        assert(DirectEorSourceCallsActive() && NativeEorReplayActive());
        return 1; // HULK_XEX_BRIDGE_UNHANDLED
    });
    assert(unhandled==1 && GetMode()==0);

    SetMode(kCaptureSourceCalls);
    const auto rejected=RunDirectEorSourceCapture([] {
        assert(GetMode()==kDirectEorMode);
        return -3; // capture exception
    });
    assert(rejected==-3 && GetMode()==kCaptureSourceCalls);

    const auto accepted=RunDirectEorSourceCapture([] {
        assert(GetMode()==kDirectEorMode);
        return 0;
    });
    assert(accepted==0 && GetMode()==kDirectEorMode);

    DeactivateDirectEor();
    assert(GetMode() == 0);
    return 0;
}
