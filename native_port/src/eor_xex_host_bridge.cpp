#include "xex_guest_runtime_api.h"

#include "eor_native_startup.h"
#include "eor_xdk_hook_bridge.h"
#include "eor_xex_guest_context_view.h"

#include <cstdint>

namespace {

using hulk::eor::guest::XexPpcContextView;
using hulk::eor::xdk::OriginalSourceCall;

bool ToOriginalSourceCall(uint32_t function, OriginalSourceCall& role) noexcept {
    switch (function) {
        case HULK_XEX_D3DDEVICE_DRAW_VERTICES:
            role = OriginalSourceCall::DrawVertices;
            return true;
        case HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES:
            role = OriginalSourceCall::DrawIndexedVertices;
            return true;
        case HULK_XEX_D3DDEVICE_DRAW_VERTICES_UP:
            role = OriginalSourceCall::DrawVerticesUP;
            return true;
        case HULK_XEX_D3DDEVICE_SET_RENDER_TARGET:
            role = OriginalSourceCall::SetRenderTarget;
            return true;
        case HULK_XEX_D3DDEVICE_SET_DEPTH_STENCIL_SURFACE:
            role = OriginalSourceCall::SetDepthStencilSurface;
            return true;
        case HULK_XEX_D3DDEVICE_CLEAR_F:
            role = OriginalSourceCall::ClearF;
            return true;
        case HULK_XEX_D3DDEVICE_RESOLVE:
            role = OriginalSourceCall::Resolve;
            return true;
        case HULK_XEX_D3DDEVICE_BEGIN_TILING:
            role = OriginalSourceCall::BeginTiling;
            return true;
        case HULK_XEX_D3DDEVICE_END_TILING:
            role = OriginalSourceCall::EndTiling;
            return true;
        case HULK_XEX_D3DDEVICE_SWAP:
            role = OriginalSourceCall::Present;
            return true;
        default:
            return false;
    }
}

PPCContext MakeReXContext(HulkXexPpcRegistersV1& source) noexcept {
    XexPpcContextView<HulkXexPpcRegistersV1> view(source);
    PPCContext context{};

    context.r1.u64 = view.r1.u64;
    context.r3.u64 = view.r3.u64;
    context.r4.u64 = view.r4.u64;
    context.r5.u64 = view.r5.u64;
    context.r6.u64 = view.r6.u64;
    context.r7.u64 = view.r7.u64;
    context.r8.u64 = view.r8.u64;
    context.r9.u64 = view.r9.u64;
    context.r10.u64 = view.r10.u64;
    context.r13.u64 = view.r13.u64;
    context.r19.u64 = view.r19.u64;
    context.r23.u64 = view.r23.u64;
    context.r24.u64 = view.r24.u64;
    context.r27.u64 = view.r27.u64;
    context.r28.u64 = view.r28.u64;
    context.r30.u64 = view.r30.u64;
    context.r31.u64 = view.r31.u64;
    context.f1.f64 = view.f1.f64;
    context.lr = view.lr;
    context.fpscr.setcsr(view.fpscr.getcsr());
    return context;
}

} // namespace

extern "C" int32_t HulkNativeCaptureXexSourceCall(
    void* host_user, const HulkXexGuestCallV1* guest_call) noexcept {
    (void)host_user;
    if (!guest_call ||
        guest_call->struct_size < sizeof(HulkXexGuestCallV1) ||
        guest_call->abi_version != HULK_XEX_GUEST_BRIDGE_ABI_V1 ||
        !guest_call->guest_memory_base ||
        guest_call->guest_memory_size != HULK_XEX_GUEST_ADDRESS_SPACE_BYTES) {
        return HULK_XEX_BRIDGE_INVALID_ARGUMENT;
    }

    OriginalSourceCall role{};
    if (!ToOriginalSourceCall(guest_call->guest_function, role))
        return HULK_XEX_BRIDGE_UNHANDLED;
    if (!hulk::eor::xdk::CaptureEnabled())
        return HULK_XEX_BRIDGE_CAPTURE_DISABLED;

    try {
        // Separate snapshots: no cast or shared layout between the two PPC ABIs.
        auto registers = guest_call->registers;
        auto context = MakeReXContext(registers);
        auto* guest_base = static_cast<uint8_t*>(guest_call->guest_memory_base);
        hulk::eor::xdk::CaptureOriginalSourceCall(
            role, guest_call->guest_function, context, guest_base);

        // Present closes the exact source timeline. The EoR frame executor
        // remains the only Vulkan presenter; this callback issues no GPU work.
        if (role == OriginalSourceCall::Present)
            hulk::eor::xdk::FinishOriginalPresent();
        return HULK_XEX_BRIDGE_OK;
    } catch (...) {
        return HULK_XEX_BRIDGE_EXCEPTION;
    }
}

extern "C" int32_t HulkNativeBuildXexHostServicesV1(
    HulkXexHostServicesV1* services) {
    if (!services) return HULK_XEX_BRIDGE_INVALID_ARGUMENT;
    *services = {};
    services->struct_size = sizeof(HulkXexHostServicesV1);
    services->abi_version = HULK_XEX_GUEST_BRIDGE_ABI_V1;
    services->source_call = &HulkNativeCaptureXexSourceCall;
    return HULK_XEX_BRIDGE_OK;
}
