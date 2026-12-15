#include "eor_xex_runtime_mode.h"

namespace hulk::eor::xdk::xex_runtime {
int32_t RunDirectEorSourceCapture(SourceCaptureCallback capture,
                                  void* context) noexcept {
    if(!capture)return HULK_XEX_BRIDGE_INVALID_ARGUMENT;
    try {
        std::lock_guard<std::recursive_mutex> lock(g_mode_mutex);
        const uint32_t previous=GetMode();
        ActivateDirectEor();
        try {
            const int32_t result=capture(context);
            if(result!=HULK_XEX_BRIDGE_OK)SetMode(previous);
            return result;
        } catch(...) {
            SetMode(previous);
            return HULK_XEX_BRIDGE_EXCEPTION;
        }
    } catch(...) {
        return HULK_XEX_BRIDGE_EXCEPTION;
    }
}
} // namespace hulk::eor::xdk::xex_runtime
