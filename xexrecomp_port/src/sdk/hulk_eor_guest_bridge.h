#pragma once
#include "cpu/ppc_context.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "hulk_eor_host_services.h"
#include <cstdint>
namespace hulk::xex6534 {
struct NestedGuestCallContext { kernel::Thread* thread=nullptr; PPCContext* context=nullptr; };
inline int32_t NestedGuestCall(void* opaque,uint32_t fn,const uint32_t* args,uint32_t count,uint32_t* result) noexcept {
    const auto* s=static_cast<const NestedGuestCallContext*>(opaque);
    if(!s || !s->thread || !s->context || kernel::Current()!=s->thread ||
       s->thread->ctx!=s->context || !fn || (fn&3u) || count>32u || (count&&!args))
        return HULK_XEX_BRIDGE_INVALID_ARGUMENT;
    try {
        const uint64_t value=kernel::CallGuest(*s->context,fn,args,count);
        if(result)*result=static_cast<uint32_t>(value);
        return HULK_XEX_BRIDGE_OK;
    } catch(...) { return HULK_XEX_BRIDGE_EXCEPTION; }
}
inline int32_t DispatchSourceCall(uint32_t fn,PPCContext& ctx,uint8_t* base) noexcept {
    if(!g_host_services.Enabled())return HULK_XEX_BRIDGE_CAPTURE_DISABLED;
    if(!fn || (fn&3u) || !base || base!=mem::Base())
        return HULK_XEX_BRIDGE_INVALID_ARGUMENT;
    HulkXexGuestCallV1 call{};
    call.struct_size=sizeof(call); call.abi_version=HULK_XEX_GUEST_BRIDGE_ABI_V1; call.guest_function=fn;
    for(uint32_t i=0;i<32;++i){call.registers.r[i]=ctx.r[i];call.registers.f[i]=ctx.f[i];}
    call.registers.lr=ctx.lr; call.guest_memory_base=base; call.guest_memory_size=HULK_XEX_GUEST_ADDRESS_SPACE_BYTES;
    NestedGuestCallContext nested{kernel::Current(),&ctx};
    if(nested.thread && nested.thread->ctx==&ctx){call.guest_thread_token=&nested;call.nested_guest_call=&NestedGuestCall;}
    return g_host_services.Dispatch(&call);
}
} // namespace hulk::xex6534

// Consume the XEX runtime's pending BeginVertices copy only after EoR
// captured the corresponding EndVertices source draw. A pending command-buffer
// draw or a draw not yet ended is discarded and reported as unsupported.
extern "C" int32_t HulkXexConsumePendingVerticesV1(
    uint32_t device, int32_t captured_by_eor) noexcept;
