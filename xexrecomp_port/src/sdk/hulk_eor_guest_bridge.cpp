#include "hulk_eor_guest_bridge.h"
extern "C" int32_t HulkXexRuntimeInstallHostServicesV1(const HulkXexHostServicesV1* s) {
    return hulk::xex6534::g_host_services.Install(s);
}
extern "C" int32_t HulkXexRuntimeDisableHostServicesV1(void) {
    hulk::xex6534::g_host_services.Disable();
    return HULK_XEX_BRIDGE_OK;
}
