// Native XEXRecomp instruction hooks. Correspond to the four original
// verified USA patches in ci/patch_hulk_tu1_*.py, not a PAL XEXP install.
#include "cpu/ppc_ops.h"
#include "gpu/backend.h"
#include "sdk/hulk_eor_guest_bridge.h"
#include "tu1_semantics.h"

namespace fix = hulk::xex::tu1;

PPC_HOST_API bool HulkTUWaterOrigin(PPCContext& ctx, uint8_t* base) {
    PPC_ST32(uint32_t(ctx.r[31]) + 220u, fix::OriginBits(ctx.f[11]));
    return true;
}
PPC_HOST_API bool HulkTUWaterScale(PPCContext& ctx, uint8_t*) {
    ctx.f[0] = fix::Scale(ctx.f[12]);
    return true;
}
PPC_HOST_API bool HulkTUWaterTarget(PPCContext& ctx, uint8_t*) {
    ctx.f[0] = fix::Target(ctx.f[0], ctx.f[13], ctx.f[10]);
    return true;
}
PPC_HOST_API bool HulkTUWaterActor(PPCContext& ctx, uint8_t* base) {
    const uint32_t actor_y = PPC_LD32(uint32_t(ctx.r[4]) + 84u);
    ctx.f[11] = double(std::bit_cast<float>(actor_y));
    PPC_ST32(uint32_t(ctx.r[31]) + 196u, actor_y);
    return true;
}
PPC_HOST_API bool HulkTUWaterHeight(PPCContext& ctx, uint8_t*) {
    ctx.f[29] = ctx.f[0];
    return true;
}
PPC_HOST_API void HulkTUWaterExit(PPCContext& ctx, uint8_t* base) {
    const uint32_t actor = PPC_LD32(uint32_t(ctx.r[31]) + 164u);
    PPC_ST8(actor + 1005u, 0);
}
PPC_HOST_API bool HulkTULedgeRegion(PPCContext& ctx, uint8_t*) {
    return fix::RejectLedge(ctx.f[30], ctx.f[29], ctx.f[28]);
}

// Called by verified instruction hooks immediately after the original
// USA EndVertices helper returns. The helper itself remains guest PPC, so
// its dynamic-ring/end-pointer write is never skipped or duplicated here.
PPC_HOST_API void HulkCaptureEndVertices(PPCContext& ctx, uint8_t* base) {
    const int32_t status = ::hulk::xex6534::DispatchSourceCall(
        HULK_XEX_D3DDEVICE_END_VERTICES, ctx, base);
    if (status == HULK_XEX_BRIDGE_CAPTURE_DISABLED) return;

    // The EoR capture above copied the dynamic vertex/index payload. Remove
    // the XEX runtime's pending copy now, before its next FlushVertices call
    // can submit a duplicate draw to the legacy renderer.
    const int32_t pending = ::HulkXexConsumePendingVerticesV1(
        uint32_t(ctx.r[3]), status == HULK_XEX_BRIDGE_OK ? 1 : 0);
    if (status != HULK_XEX_BRIDGE_OK || pending != HULK_XEX_BRIDGE_OK)
        gpu::NoRenderer();
}
