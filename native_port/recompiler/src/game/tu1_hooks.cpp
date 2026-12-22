// Native XEXRecomp instruction hooks. Correspond to the four original
// verified USA patches in ci/patch_hulk_tu1_*.py, not a PAL XEXP install.
#include "cpu/ppc_ops.h"
#include "sdk/hulk_eor_guest_bridge.h"
#include "eor_guest_memory.h"
#include "eor_original_item_draw_owner.h"
#include "eor_xdk_fmod_bridge.h"
#include "eor_xdk_source_scope_state.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include "tu1_semantics.h"

namespace hulk { bool GameWindowRequestClose(); }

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

// Runs after the original three-instruction USA helper has completed.
// The generated __imp__ body is called exactly once; the host capture is
// layered after its guest-memory update, without instruction-site hooks.
static void HulkCaptureEndVerticesAfterOriginal(PPCContext& ctx, uint8_t* base) {
    const int32_t status = ::hulk::xex6534::DispatchSourceCall(
        HULK_XEX_D3DDEVICE_END_VERTICES, ctx, base);
    if (status == HULK_XEX_BRIDGE_CAPTURE_DISABLED) return;

    // The EoR capture above copied the dynamic vertex/index payload. Remove
    // the XEX runtime's pending copy now, before its next FlushVertices call
    // can submit a duplicate draw to the legacy renderer.
    const int32_t pending = ::HulkXexConsumePendingVerticesV1(
        uint32_t(ctx.r[3]), status == HULK_XEX_BRIDGE_OK ? 1 : 0);
    if (status != HULK_XEX_BRIDGE_OK || pending != HULK_XEX_BRIDGE_OK) {
        // Native EoR failure path: never import the retired SDK renderer.
        (void)HulkNativeDisableXexHostServicesV1();
        (void)::hulk::GameWindowRequestClose();
        kernel::Shutdown(1);
    }
}

PPC_EXTERN_FUNC(__imp__sub_8288D8F8);
PPC_FUNC(sub_8288D8F8) {
    __imp__sub_8288D8F8(ctx, base);
    HulkCaptureEndVerticesAfterOriginal(ctx, base);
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
        const bool geometry_entry=method==0x82667648u ||
            method==0x826676C0u || method==0x8268BF98u;
        const bool actual_draw=IsUsaItemDrawEntry(method);
        if(geometry_entry) {
            geometry_entered_=true;
            previous_geometry_=g_engine_geometry_entry;
            previous_geometry_base_=g_engine_geometry_base;
            g_engine_geometry_entry.reset();
            g_engine_geometry_base=nullptr;
            if(base && g_host_services.Enabled()) {
                const auto kind=method==0x82667648u?
                    hulk::eor::native::EngineGeometryKind::IndexedTriangles:
                    method==0x826676C0u?
                    hulk::eor::native::EngineGeometryKind::Points:
                    hulk::eor::native::EngineGeometryKind::ScreenStrip;
                const uint32_t geometry=static_cast<uint32_t>(ctx.r[3]);
                const uint32_t engine=static_cast<uint32_t>(ctx.r[4]);
                if(geometry && engine) {
                    g_engine_geometry_entry=hulk::eor::native::EngineGeometryEntry{
                        kind,geometry,engine};
                    g_engine_geometry_base=base;
                }
            }
        }
        if(!g_host_services.Enabled() || !g_source_shader_method_depth ||
           g_source_shader_rejected_nesting ||
           (!actual_draw && !ProvenUsaEorRenderItemMethodEntry(method)))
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

        // A sibling must not inherit a prior item's descriptor.
        g_applied_item_material={};
        parent.original_engine_item_method_guest=0;
        parent.original_engine_render_item_guest=0;
        parent.original_engine_render_item_context_guest=0;
        parent.original_engine_render_item_vtable_guest=0;
        parent.original_engine_render_item_material_guest=0;
        parent.original_engine_item_material_source_verified=false;
        parent.original_engine_item_abi_verified=false;

        if(actual_draw) {
            auto read=[&](uint32_t address,uint8_t* data,size_t bytes) {
                return ReadOriginalEorGuest(base,address,
                    reinterpret_cast<std::byte*>(data),bytes);
            };
            struct VerifiedCode {uint8_t* base=nullptr;bool valid=false;};
            static thread_local VerifiedCode verified_code;
            if(verified_code.base!=base)
                verified_code={base,base && VerifyUsaItemDrawCode(read)};
            if(!verified_code.valid)return;
            const UsaItemDrawRegisters regs{
                method,static_cast<uint32_t>(ctx.lr),
                static_cast<uint32_t>(ctx.r[3]),static_cast<uint32_t>(ctx.r[4]),
                static_cast<uint32_t>(ctx.r[31]),static_cast<uint32_t>(ctx.r[28]),
                static_cast<uint32_t>(ctx.r[23]),static_cast<uint32_t>(ctx.r[27]),
                static_cast<uint32_t>(ctx.r[30]),static_cast<uint32_t>(ctx.r[24]),
                static_cast<uint32_t>(ctx.r[19])};
            const auto owner=ReadUsaItemDrawOwner(regs,read);
            if(!owner || !parent.original_shader_method_vtable_verified ||
               regs.shader!=parent.original_shader_instance_guest ||
               owner->shader_vtable!=parent.original_shader_vtable_guest ||
               !ProvenUsaEorRenderItemMethodVtablePair(
                   owner->method,owner->shader_vtable))
                return;
            parent.original_engine_item_method_guest=owner->method;
            parent.original_engine_render_item_guest=regs.item;
            parent.original_engine_render_item_context_guest=regs.context;
            parent.original_engine_render_item_vtable_guest=owner->item_vtable;
            parent.original_engine_render_item_material_guest=owner->material;
            parent.original_engine_item_material_source_verified=owner->material!=0u;
            parent.original_engine_item_abi_verified=true;
            if(owner->material && prior_applied_material_.descriptor==owner->material)
                g_applied_item_material=prior_applied_material_;
            return;
        }

        // Original item virtual methods are reached only by the source
        // bctrl at 0x82642BD4. Validate the live shader and item vtables,
        // source LR and saved nonvolatile registers before retaining owner.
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
        }
    }

    ~DirectEorRenderItemScope() noexcept {
        using namespace hulk::eor::xdk;
        if(geometry_entered_) {
            g_engine_geometry_entry=previous_geometry_;
            g_engine_geometry_base=previous_geometry_base_;
        }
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
    std::optional<hulk::eor::native::EngineGeometryEntry> previous_geometry_{};
    uint8_t* previous_geometry_base_=nullptr;
    uint32_t owning_shader_instance_=0;
    uint32_t previous_method_=0,previous_item_=0,previous_context_=0;
    uint32_t previous_item_vtable_=0,previous_material_=0;
    uint8_t shader_source_depth_=0;
    bool previous_material_verified_=false,previous_verified_=false;
    bool touched_=false,geometry_entered_=false;
};
void ObserveDirectEorShaderPass(PPCContext& ctx,uint8_t* base) noexcept {
    using namespace hulk::eor::xdk;
    if(!g_host_services.Enabled() || !base)return;
    const uint32_t context=static_cast<uint32_t>(ctx.r[3]);
    const uint32_t state=static_cast<uint32_t>(ctx.r[4]);
    if(!context || !state)return;

    g_source_pass_history.Remember(base,context,state,ReadOriginalEorGuest);
    g_last_source_pass={base,context,state};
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
// Explicit PPC_FUNC names are required: pinned xex_recomp's FindOverrides scans literal sub_XXXXXXXX tokens.
PPC_EXTERN_FUNC(__imp__sub_826432F0);
PPC_FUNC(sub_826432F0) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x826432F0u,ctx,base);
    __imp__sub_826432F0(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82651978);
PPC_FUNC(sub_82651978) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x82651978u,ctx,base);
    __imp__sub_82651978(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82652420);
PPC_FUNC(sub_82652420) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x82652420u,ctx,base);
    __imp__sub_82652420(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82652B60);
PPC_FUNC(sub_82652B60) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x82652B60u,ctx,base);
    __imp__sub_82652B60(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8265B420);
PPC_FUNC(sub_8265B420) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x8265B420u,ctx,base);
    __imp__sub_8265B420(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82662780);
PPC_FUNC(sub_82662780) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x82662780u,ctx,base);
    __imp__sub_82662780(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82665288);
PPC_FUNC(sub_82665288) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x82665288u,ctx,base);
    __imp__sub_82665288(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82665500);
PPC_FUNC(sub_82665500) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x82665500u,ctx,base);
    __imp__sub_82665500(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82668D50);
PPC_FUNC(sub_82668D50) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x82668D50u,ctx,base);
    __imp__sub_82668D50(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82669630);
PPC_FUNC(sub_82669630) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x82669630u,ctx,base);
    __imp__sub_82669630(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8266A0C0);
PPC_FUNC(sub_8266A0C0) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x8266A0C0u,ctx,base);
    __imp__sub_8266A0C0(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8266C668);
PPC_FUNC(sub_8266C668) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x8266C668u,ctx,base);
    __imp__sub_8266C668(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8266CC28);
PPC_FUNC(sub_8266CC28) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x8266CC28u,ctx,base);
    __imp__sub_8266CC28(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8266D6D0);
PPC_FUNC(sub_8266D6D0) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x8266D6D0u,ctx,base);
    __imp__sub_8266D6D0(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8266DDD0);
PPC_FUNC(sub_8266DDD0) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x8266DDD0u,ctx,base);
    __imp__sub_8266DDD0(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8266E520);
PPC_FUNC(sub_8266E520) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x8266E520u,ctx,base);
    __imp__sub_8266E520(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8266EB88);
PPC_FUNC(sub_8266EB88) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x8266EB88u,ctx,base);
    __imp__sub_8266EB88(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8266F198);
PPC_FUNC(sub_8266F198) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x8266F198u,ctx,base);
    __imp__sub_8266F198(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8266FEF8);
PPC_FUNC(sub_8266FEF8) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x8266FEF8u,ctx,base);
    __imp__sub_8266FEF8(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82670738);
PPC_FUNC(sub_82670738) {
    ::hulk::xex6534::DirectEorShaderMethodScope scope(0x82670738u,ctx,base);
    __imp__sub_82670738(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8263DCD0);
PPC_FUNC(sub_8263DCD0) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x8263DCD0u,ctx,base);
    __imp__sub_8263DCD0(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82642370);
PPC_FUNC(sub_82642370) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x82642370u,ctx,base);
    __imp__sub_82642370(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82662108);
PPC_FUNC(sub_82662108) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x82662108u,ctx,base);
    __imp__sub_82662108(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82663270);
PPC_FUNC(sub_82663270) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x82663270u,ctx,base);
    __imp__sub_82663270(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82663AA8);
PPC_FUNC(sub_82663AA8) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x82663AA8u,ctx,base);
    __imp__sub_82663AA8(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82663EF8);
PPC_FUNC(sub_82663EF8) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x82663EF8u,ctx,base);
    __imp__sub_82663EF8(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82664338);
PPC_FUNC(sub_82664338) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x82664338u,ctx,base);
    __imp__sub_82664338(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82664630);
PPC_FUNC(sub_82664630) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x82664630u,ctx,base);
    __imp__sub_82664630(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82664EE0);
PPC_FUNC(sub_82664EE0) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x82664EE0u,ctx,base);
    __imp__sub_82664EE0(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82664F88);
PPC_FUNC(sub_82664F88) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x82664F88u,ctx,base);
    __imp__sub_82664F88(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82665160);
PPC_FUNC(sub_82665160) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x82665160u,ctx,base);
    __imp__sub_82665160(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_826656C8);
PPC_FUNC(sub_826656C8) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x826656C8u,ctx,base);
    __imp__sub_826656C8(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82665988);
PPC_FUNC(sub_82665988) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x82665988u,ctx,base);
    __imp__sub_82665988(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82666090);
PPC_FUNC(sub_82666090) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x82666090u,ctx,base);
    __imp__sub_82666090(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_826664F8);
PPC_FUNC(sub_826664F8) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x826664F8u,ctx,base);
    __imp__sub_826664F8(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82666808);
PPC_FUNC(sub_82666808) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x82666808u,ctx,base);
    __imp__sub_82666808(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82666C70);
PPC_FUNC(sub_82666C70) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x82666C70u,ctx,base);
    __imp__sub_82666C70(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_826672D0);
PPC_FUNC(sub_826672D0) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x826672D0u,ctx,base);
    __imp__sub_826672D0(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8266B218);
PPC_FUNC(sub_8266B218) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x8266B218u,ctx,base);
    __imp__sub_8266B218(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8266B588);
PPC_FUNC(sub_8266B588) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x8266B588u,ctx,base);
    __imp__sub_8266B588(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8266B8B8);
PPC_FUNC(sub_8266B8B8) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x8266B8B8u,ctx,base);
    __imp__sub_8266B8B8(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8266C8D0);
PPC_FUNC(sub_8266C8D0) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x8266C8D0u,ctx,base);
    __imp__sub_8266C8D0(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_82667648);
PPC_FUNC(sub_82667648) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x82667648u,ctx,base);
    __imp__sub_82667648(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_826676C0);
PPC_FUNC(sub_826676C0) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x826676C0u,ctx,base);
    __imp__sub_826676C0(ctx,base);
}

PPC_EXTERN_FUNC(__imp__sub_8268BF98);
PPC_FUNC(sub_8268BF98) {
    ::hulk::xex6534::DirectEorRenderItemScope scope(0x8268BF98u,ctx,base);
    __imp__sub_8268BF98(ctx,base);
}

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

 // The original USA EventSystem update is the native FMOD adapter's only
 // clock/lifecycle boundary. Verify its body and owner before the call,
 // execute the guest function exactly once, then sample its actual delta.
 // Original FMOD playback remains authoritative; this does not replace it.
PPC_EXTERN_FUNC(__imp__sub_82841DB0);
PPC_FUNC(sub_82841DB0) {
    auto stamp = ::hulk::eor::xdk::CaptureOriginalFmodUpdate(
        static_cast<uint32_t>(ctx.r[3]), base);
    __imp__sub_82841DB0(ctx, base);
    ::hulk::eor::xdk::FinishOriginalFmodUpdate(
        stamp, static_cast<uint32_t>(ctx.r[3]), base);
}

