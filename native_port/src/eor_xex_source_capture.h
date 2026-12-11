#pragma once

#include "xex_guest_runtime_api.h"

#include <cstdint>

namespace hulk::eor::xdk {

// Direct XEX register snapshot entry. This API intentionally exposes no
// ReXGlue PPCContext type and never aliases either runtime's register layout.
int32_t CaptureOriginalXexSourceCall(
    uint32_t guest_function,
    const HulkXexPpcRegistersV1& registers,
    uint8_t* guest_memory_base) noexcept;

} // namespace hulk::eor::xdk
