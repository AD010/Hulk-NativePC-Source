#include "xex_guest_runtime_api.h"
#include "eor_xex_source_capture.h"
#include "eor_xex_runtime_mode.h"

#include <cstdint>

extern "C" int32_t HulkNativeCaptureXexSourceCall(
    void* host_user,const HulkXexGuestCallV1* guest_call) noexcept {
    (void)host_user;
    if(!guest_call ||
       guest_call->struct_size<sizeof(HulkXexGuestCallV1) ||
       guest_call->abi_version!=HULK_XEX_GUEST_BRIDGE_ABI_V1 ||
       !guest_call->guest_memory_base ||
       guest_call->guest_memory_size!=HULK_XEX_GUEST_ADDRESS_SPACE_BYTES)
        return HULK_XEX_BRIDGE_INVALID_ARGUMENT;

    // CaptureEnabled() consults DirectEorSourceCallsActive(), so activate
    // for the duration of this candidate call. An unhandled/rejected guest
    // function rolls the mode back instead of stealing renderer ownership.
    return hulk::eor::xdk::xex_runtime::RunDirectEorSourceCapture([&] {
        return hulk::eor::xdk::CaptureOriginalXexSourceCall(
            guest_call->guest_function,guest_call->registers,
            static_cast<uint8_t*>(guest_call->guest_memory_base));
    });
}

extern "C" int32_t HulkNativeBuildXexHostServicesV1(
    HulkXexHostServicesV1* services) {
    if(!services)return HULK_XEX_BRIDGE_INVALID_ARGUMENT;
    *services={};
    services->struct_size=sizeof(HulkXexHostServicesV1);
    services->abi_version=HULK_XEX_GUEST_BRIDGE_ABI_V1;
    services->source_call=&HulkNativeCaptureXexSourceCall;
    // Constructing a callback table alone does not take renderer ownership.
    return HULK_XEX_BRIDGE_OK;
}

extern "C" int32_t HulkNativeEnableXexHostServicesV1(void) {
    hulk::eor::xdk::xex_runtime::ActivateDirectEor();
    return HULK_XEX_BRIDGE_OK;
}

extern "C" int32_t HulkNativeDisableXexHostServicesV1(void) {
    hulk::eor::xdk::xex_runtime::DeactivateDirectEor();
    return HULK_XEX_BRIDGE_OK;
}
