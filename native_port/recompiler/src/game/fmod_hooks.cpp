// Direct XEXRecomp FMOD clock adapter.
// Kept outside tu1_hooks.cpp so the renderer-only source-scope inventory
// remains exact. The pinned XexRecomp.cmake add_xex_image() collects
// every src/game/*.cpp file for this target.
#include "cpu/ppc_ops.h"
#include "eor_xdk_fmod_bridge.h"

#include <cstdint>

PPC_EXTERN_FUNC(__imp__sub_82841DB0);
PPC_FUNC(sub_82841DB0) {
    auto stamp = ::hulk::eor::xdk::CaptureOriginalFmodUpdate(
        static_cast<uint32_t>(ctx.r[3]), base);
    __imp__sub_82841DB0(ctx, base);
    ::hulk::eor::xdk::FinishOriginalFmodUpdate(
        stamp, static_cast<uint32_t>(ctx.r[3]), base);
}
