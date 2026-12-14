// Native XEXRecomp instruction hooks. Correspond to the four original
// verified USA patches in ci/patch_hulk_tu1_*.py, not a PAL XEXP install.
#include "cpu/ppc_ops.h"
#include "gpu/backend.h"
#include "sdk/hulk_eor_guest_bridge.h"
#include "eor_guest_memory.h"
#include "eor_xdk_source_scope_state.h"
#include <array>
#include <cstddef>
#include <cstdint>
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


namespace hulk::xex6534 {
namespace {

bool ReadOriginalEorGuest(void* base,uint32_t address,
                          std::byte* output,size_t length) noexcept {
    return hulk::eor::guest_memory::Read(base,address,output,length);
}

std::optional<uint32_t> OriginalEorGuestWord(void* base,uint32_t address) noexcept {
    std::array<std::byte,4> bytes{};
    if(!ReadOriginalEorGuest(base,address,bytes.data(),bytes.size()))return {};
    return hulk::eor::xdk::MaterialWord(bytes.data());
}

} // namespace

// These wrappers execute on the original recompiled PPC thread and share
// ownership TLS with the existing NativePC Draw producer. No ReX PPCContext
// conversion, guessed caller, guest write or process-global "current shader".
class DirectEorShaderMethodScope final {
public:
    DirectEorShaderMethodScope(uint32_t method,const PPCContext& ctx,
                               uint8_t* base) noexcept {
        using namespace hulk::eor::xdk;
        if(!g_host_services.Enabled() || !ProvenUsaEorShaderMethodEntry(method))
            return;

        prior_applied_material_=g_applied_item_material;
        prior_shader_depth_=g_source_shader_method_depth;
        prior_rejected_nesting_=g_source_shader_rejected_nesting;
        if(prior_shader_depth_)
            prior_shader_instance_=
                g_source_shader_method_stack[prior_shader_depth_-1u].original_shader_instance_guest;
        touched_material_=true;
        g_applied_item_material={};

        const auto reject=[&]() noexcept {
            ++g_source_shader_rejected_nesting;
            suppressed_=true;
        };
        const uint64_t object64=ctx.r[3];
        if(g_source_shader_rejected_nesting || !base || !object64 ||
           object64>UINT32_MAX ||
           g_source_shader_method_depth>=g_source_shader_method_stack.size()) {
            reject();
            return;
        }
        const uint32_t object=static_cast<uint32_t>(object64);
        const auto vtable=OriginalEorGuestWord(base,object);
        if(!vtable || !ProvenUsaEorShaderMethodVtablePair(method,*vtable)) {
            reject();
            return;
        }

        OriginalEorShaderMethodAtDraw scope{};
        scope.original_shader_method_guest=method;
        scope.original_shader_instance_guest=object;
        scope.original_shader_vtable_guest=*vtable;
        scope.source_r4_through_r7={
            static_cast<uint32_t>(ctx.r[4]),static_cast<uint32_t>(ctx.r[5]),
            static_cast<uint32_t>(ctx.r[6]),static_cast<uint32_t>(ctx.r[7])};
        scope.nesting_depth=static_cast<uint8_t>(g_source_shader_method_depth+1u);
        scope.original_shader_method_vtable_verified=true;
        g_source_shader_method_stack[g_source_shader_method_depth++]=scope;
        active_=true;
    }

    ~DirectEorShaderMethodScope() noexcept {
        using namespace hulk::eor::xdk;
        if(!touched_material_)return;
        if(suppressed_ && g_source_shader_rejected_nesting)
            --g_source_shader_rejected_nesting;
        if(active_ && g_source_shader_method_depth)
            --g_source_shader_method_depth;
        const bool same_parent=!prior_shader_depth_ ||
            (g_source_shader_method_depth==prior_shader_depth_ &&
             g_source_shader_method_stack[prior_shader_depth_-1u].original_shader_instance_guest==
                 prior_shader_instance_);
        if(same_parent && g_source_shader_method_depth==prior_shader_depth_ &&
           g_source_shader_rejected_nesting==prior_rejected_nesting_)
            g_applied_item_material=prior_applied_material_;
        else
            g_applied_item_material={};
    }

    DirectEorShaderMethodScope(const DirectEorShaderMethodScope&)=delete;
    DirectEorShaderMethodScope& operator=(const DirectEorShaderMethodScope&)=delete;

private:
    hulk::eor::xdk::UsaAppliedMaterial prior_applied_material_{};
    uint32_t prior_shader_instance_=0;
    uint32_t prior_rejected_nesting_=0;
    uint8_t prior_shader_depth_=0;
    bool touched_material_=false;
    bool suppressed_=false;
    bool active_=false;
};

class DirectEorRenderItemScope final {
public:
    DirectEorRenderItemScope(uint32_t method,const PPCContext& ctx,
                             uint8_t* base) noexcept {
        using namespace hulk::eor::xdk;
        if(!g_host_services.Enabled() || !g_source_shader_method_depth ||
           g_source_shader_rejected_nesting || !ProvenUsaEorRenderItemMethodEntry(method))
            return;

        shader_source_depth_=g_source_shader_method_depth;
        auto& parent=g_source_shader_method_stack[shader_source_depth_-1u];
        owning_shader_instance_=parent.original_shader_instance_guest;
        previous_method_=parent.original_engine_item_method_guest;
        previous_item_=parent.original_engine_render_item_guest;
        previous_context_=parent.original_engine_render_item_context_guest;
        previous_item_vtable_=parent.original_engine_render_item_vtable_guest;
        previous_material_=parent.original_engine_render_item_material_guest;
        previous_material_verified_=parent.original_engine_item_material_source_verified;
        previous_verified_=parent.original_engine_item_abi_verified;
        prior_applied_material_=g_applied_item_material;
        touched_=true;

        // A sibling must not inherit the previous item's texture descriptor.
        g_applied_item_material={};
        parent.original_engine_item_method_guest=0;
        parent.original_engine_render_item_guest=0;
        parent.original_engine_render_item_context_guest=0;
        parent.original_engine_render_item_vtable_guest=0;
        parent.original_engine_render_item_material_guest=0;
        parent.original_engine_item_material_source_verified=false;
        parent.original_engine_item_abi_verified=false;

        // These are the exact original dispatcher registers at bctrl
        // 0x82642BD4: LR 0x82642BD8, r3/r31 shader, r4/r28 item,
        // r5/r23 render context. Other callers are not EoR item owners.
        const uint32_t shader=static_cast<uint32_t>(ctx.r[3]);
        const uint32_t item=static_cast<uint32_t>(ctx.r[4]);
        const uint32_t render_context=static_cast<uint32_t>(ctx.r[5]);
        if(!base || static_cast<uint32_t>(ctx.lr)!=0x82642BD8u ||
           !shader || shader!=owning_shader_instance_ ||
           static_cast<uint32_t>(ctx.r[31])!=shader ||
           !item || static_cast<uint32_t>(ctx.r[28])!=item ||
           static_cast<uint32_t>(ctx.r[23])!=render_context)
            return;

        const auto shader_vtable=OriginalEorGuestWord(base,shader);
        if(!shader_vtable || !parent.original_shader_method_vtable_verified ||
           *shader_vtable!=parent.original_shader_vtable_guest ||
           !ProvenUsaEorRenderItemMethodVtablePair(method,*shader_vtable))
            return;

        const auto item_vtable=OriginalEorGuestWord(base,item);
        if(!item_vtable || *item_vtable<0x82000000u || *item_vtable>0x821B1FCCu)
            return;
        const auto material_method=OriginalEorGuestWord(base,*item_vtable+48u);
        if(!material_method || *material_method<0x821B2000u ||
           *material_method>=0x82D61523u || (*material_method&3u))
            return;

        parent.original_engine_item_method_guest=method;
        parent.original_engine_render_item_guest=item;
        parent.original_engine_render_item_context_guest=render_context;
        parent.original_engine_render_item_vtable_guest=*item_vtable;
        parent.original_engine_item_abi_verified=true;
        const uint32_t source_material=static_cast<uint32_t>(ctx.r[27]);
        if(source_material && OriginalEorGuestWord(base,source_material)) {
            parent.original_engine_render_item_material_guest=source_material;
            parent.original_engine_item_material_source_verified=true;
            if(prior_applied_material_.descriptor==source_material)
                g_applied_item_material=prior_applied_material_;
        }
    }

    ~DirectEorRenderItemScope() noexcept {
        using namespace hulk::eor::xdk;
        if(!touched_)return;
        if(!shader_source_depth_ || shader_source_depth_!=g_source_shader_method_depth) {
            g_applied_item_material={};
            return;
        }
        auto& parent=g_source_shader_method_stack[shader_source_depth_-1u];
        if(parent.original_shader_instance_guest!=owning_shader_instance_) {
            g_applied_item_material={};
            return;
        }
        g_applied_item_material=prior_applied_material_;
        parent.original_engine_item_method_guest=previous_method_;
        parent.original_engine_render_item_guest=previous_item_;
        parent.original_engine_render_item_context_guest=previous_context_;
        parent.original_engine_render_item_vtable_guest=previous_item_vtable_;
        parent.original_engine_render_item_material_guest=previous_material_;
        parent.original_engine_item_material_source_verified=previous_material_verified_;
        parent.original_engine_item_abi_verified=previous_verified_;
    }

    DirectEorRenderItemScope(const DirectEorRenderItemScope&)=delete;
    DirectEorRenderItemScope& operator=(const DirectEorRenderItemScope&)=delete;

private:
    hulk::eor::xdk::UsaAppliedMaterial prior_applied_material_{};
    uint32_t owning_shader_instance_=0;
    uint32_t previous_method_=0,previous_item_=0,previous_context_=0;
    uint32_t previous_item_vtable_=0,previous_material_=0;
    uint8_t shader_source_depth_=0;
    bool previous_material_verified_=false,previous_verified_=false;
    bool touched_=false;
};

void ObserveDirectEorShaderPass(PPCContext& ctx,uint8_t* base) noexcept {
    using namespace hulk::eor::xdk;
    if(!g_host_services.Enabled() || !base)return;
    const uint32_t context=static_cast<uint32_t>(ctx.r[3]);
    const uint32_t state=static_cast<uint32_t>(ctx.r[4]);
    if(!context || !state)return;

    g_source_pass_history.Remember(base,context,state,ReadOriginalEorGuest);
    g_source_material_history.Invalidate(base,context);
    if(!g_source_shader_method_depth || g_source_shader_rejected_nesting)return;
    g_applied_item_material={};

    // Refresh every active owner whose live shader+48 really equals this
    // material context. A nested unrelated shader cannot steal the pass.
    for(uint32_t i=g_source_shader_method_depth;i>0;--i) {
        auto& owner=g_source_shader_method_stack[i-1u];
        if(!owner.original_shader_method_vtable_verified)continue;
        const auto live_context=ReadUsaLiveShaderMaterialContext(
            owner.original_shader_instance_guest,owner.original_shader_vtable_guest,
            ReadOriginalEorGuest,base);
        if(!live_context || *live_context!=context)continue;
        ClearOriginalShaderPassObservation(owner);
        const auto pass=hulk::eor::native::ReadEngineMaterialPass(
            context,state,[&](uint32_t address,std::byte* data,size_t size) {
                return ReadOriginalEorGuest(base,address,data,size);
            });
        if(!pass)continue;
        owner.original_pass_material_context_guest=pass->context;
        owner.original_pass_state_one_based=pass->state;
        owner.original_pass_vertex_handle_entry_guest=pass->vertex_entry;
        owner.original_pass_pixel_handle_entry_guest=pass->pixel_entry;
        owner.original_pass_vs_xdk_guest_object=pass->vertex_object;
        owner.original_pass_ps_xdk_guest_object=pass->pixel_object;
        owner.original_pass_state_record=pass->record;
        owner.original_pass_state_record_captured=true;
        if(pass->sampler_write_mask) {
            owner.original_pass_sampler_slot_mask=*pass->sampler_write_mask;
            owner.original_pass_sampler_slots_verified=true;
        }
    }
}

void ObserveDirectEorMaterialDescriptor(PPCContext& ctx,uint8_t* base) noexcept {
    using namespace hulk::eor::xdk;
    if(!g_host_services.Enabled() || !base)return;
    const uint32_t context=static_cast<uint32_t>(ctx.r[3]);
    const uint32_t descriptor=static_cast<uint32_t>(ctx.r[4]);
    if(!context || !descriptor)return;
    g_source_material_history.Remember(base,context,descriptor,ReadOriginalEorGuest);
    if(!g_source_shader_method_depth || g_source_shader_rejected_nesting)return;

    auto& owner=g_source_shader_method_stack[g_source_shader_method_depth-1u];
    g_applied_item_material=ReadUsaAppliedMaterial(
        context,descriptor,ReadOriginalEorGuest,base);
    if(owner.original_shader_method_guest!=0x8265B420u ||
       owner.original_shader_vtable_guest!=0x82066504u ||
       !owner.original_shader_method_vtable_verified)
        return;

    const uint32_t source_lr=static_cast<uint32_t>(ctx.lr);
    if(source_lr==0x82642C94u) {
        owner.original_decal_material_descriptor_guest=0;
        owner.original_decal_material_context_guest=0;
        owner.original_decal_material_word0=0;
        owner.original_decal_material_word8=0;
        owner.original_decal_item_material_binding_verified=false;
        return;
    }
    const uint32_t shader=owner.original_shader_instance_guest;
    if(source_lr!=0x82642CB4u || shader>UINT32_MAX-52u ||
       descriptor>UINT32_MAX-12u)
        return;
    const auto live_context=OriginalEorGuestWord(base,shader+48u);
    if(!live_context || *live_context!=context)return;
    std::array<std::byte,12> material{};
    if(!ReadOriginalEorGuest(base,descriptor,material.data(),material.size()))
        return;
    owner.original_decal_material_descriptor_guest=descriptor;
    owner.original_decal_material_context_guest=context;
    owner.original_decal_material_word0=MaterialWord(material.data());
    owner.original_decal_material_word8=MaterialWord(material.data()+8);
    owner.original_decal_item_material_binding_verified=true;
}

} // namespace hulk::xex6534

// Wrap the original USA EoR methods at their actual PPC entrypoints. Every
// wrapper calls the generated original body exactly once; the scope exists
// only across that source call and rejects mismatched vtables/callers.
#define HULK_XEX_EOR_SHADER_SCOPE(symbol,address) \
    PPC_EXTERN_FUNC(__imp__sub_##symbol); \
    PPC_FUNC(sub_##symbol) { \
        ::hulk::xex6534::DirectEorShaderMethodScope scope(address,ctx,base); \
        __imp__sub_##symbol(ctx,base); \
    }

#define HULK_XEX_EOR_ITEM_SCOPE(symbol,address) \
    PPC_EXTERN_FUNC(__imp__sub_##symbol); \
    PPC_FUNC(sub_##symbol) { \
        ::hulk::xex6534::DirectEorRenderItemScope scope(address,ctx,base); \
        __imp__sub_##symbol(ctx,base); \
    }

HULK_XEX_EOR_SHADER_SCOPE(826432F0,0x826432F0u)
HULK_XEX_EOR_SHADER_SCOPE(82651978,0x82651978u)
HULK_XEX_EOR_SHADER_SCOPE(82652420,0x82652420u)
HULK_XEX_EOR_SHADER_SCOPE(82652B60,0x82652B60u)
HULK_XEX_EOR_SHADER_SCOPE(8265B420,0x8265B420u)
HULK_XEX_EOR_SHADER_SCOPE(82662780,0x82662780u)
HULK_XEX_EOR_SHADER_SCOPE(82665288,0x82665288u)
HULK_XEX_EOR_SHADER_SCOPE(82665500,0x82665500u)
HULK_XEX_EOR_SHADER_SCOPE(82668D50,0x82668D50u)
HULK_XEX_EOR_SHADER_SCOPE(82669630,0x82669630u)
HULK_XEX_EOR_SHADER_SCOPE(8266A0C0,0x8266A0C0u)
HULK_XEX_EOR_SHADER_SCOPE(8266C668,0x8266C668u)
HULK_XEX_EOR_SHADER_SCOPE(8266CC28,0x8266CC28u)
HULK_XEX_EOR_SHADER_SCOPE(8266D6D0,0x8266D6D0u)
HULK_XEX_EOR_SHADER_SCOPE(8266DDD0,0x8266DDD0u)
HULK_XEX_EOR_SHADER_SCOPE(8266E520,0x8266E520u)
HULK_XEX_EOR_SHADER_SCOPE(8266EB88,0x8266EB88u)
HULK_XEX_EOR_SHADER_SCOPE(8266F198,0x8266F198u)
HULK_XEX_EOR_SHADER_SCOPE(8266FEF8,0x8266FEF8u)
HULK_XEX_EOR_SHADER_SCOPE(82670738,0x82670738u)

HULK_XEX_EOR_ITEM_SCOPE(8263DCD0,0x8263DCD0u)
HULK_XEX_EOR_ITEM_SCOPE(82642370,0x82642370u)
HULK_XEX_EOR_ITEM_SCOPE(82662108,0x82662108u)
HULK_XEX_EOR_ITEM_SCOPE(82663270,0x82663270u)
HULK_XEX_EOR_ITEM_SCOPE(82663AA8,0x82663AA8u)
HULK_XEX_EOR_ITEM_SCOPE(82663EF8,0x82663EF8u)
HULK_XEX_EOR_ITEM_SCOPE(82664338,0x82664338u)
HULK_XEX_EOR_ITEM_SCOPE(82664630,0x82664630u)
HULK_XEX_EOR_ITEM_SCOPE(82664EE0,0x82664EE0u)
HULK_XEX_EOR_ITEM_SCOPE(82664F88,0x82664F88u)
HULK_XEX_EOR_ITEM_SCOPE(82665160,0x82665160u)
HULK_XEX_EOR_ITEM_SCOPE(826656C8,0x826656C8u)
HULK_XEX_EOR_ITEM_SCOPE(82665988,0x82665988u)
HULK_XEX_EOR_ITEM_SCOPE(82666090,0x82666090u)
HULK_XEX_EOR_ITEM_SCOPE(826664F8,0x826664F8u)
HULK_XEX_EOR_ITEM_SCOPE(82666808,0x82666808u)
HULK_XEX_EOR_ITEM_SCOPE(82666C70,0x82666C70u)
HULK_XEX_EOR_ITEM_SCOPE(826672D0,0x826672D0u)
HULK_XEX_EOR_ITEM_SCOPE(8266B218,0x8266B218u)
HULK_XEX_EOR_ITEM_SCOPE(8266B588,0x8266B588u)
HULK_XEX_EOR_ITEM_SCOPE(8266B8B8,0x8266B8B8u)
HULK_XEX_EOR_ITEM_SCOPE(8266C8D0,0x8266C8D0u)

#undef HULK_XEX_EOR_SHADER_SCOPE
#undef HULK_XEX_EOR_ITEM_SCOPE

PPC_EXTERN_FUNC(__imp__sub_825F84C0);
PPC_FUNC(sub_825F84C0) {
    ::hulk::xex6534::ObserveDirectEorShaderPass(ctx,base);
    __imp__sub_825F84C0(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_825F8A50);
PPC_FUNC(sub_825F8A50) {
    ::hulk::xex6534::ObserveDirectEorMaterialDescriptor(ctx,base);
    __imp__sub_825F8A50(ctx,base);
}

