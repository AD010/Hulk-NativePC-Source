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
    assert(GetMode() == 0);
    return 0;
}
