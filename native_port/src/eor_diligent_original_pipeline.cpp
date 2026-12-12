#include "eor_diligent_original_pipeline.h"
#include "eor_spirv_rectlist_interface.h"
#include "eor_spirv_clip_position.h"
#include "eor_physical_depth_attachment.h"
#include "eor_spirv_point_size.h"
#include "eor_xenos_topology.h"
#include "eor_rectlist_raster_policy.h"
#include "eor_rectlist_depth_bias.h"
#include "eor_spirv_line_interpolation.h"
#include "RenderDevice.h"
#include "ShaderResourceBinding.h"
#include "Shader.h"
#include <stdexcept>
#include <array>
namespace hulk::eor::gpu {
namespace {
// The standalone pinned Vulkan backend exposes absolute float bias.
// Legacy host-only builds may still have an unpatched Diligent header;
// refuse nonzero constants there rather than truncate them to an integer.
template<class Rasterizer>
bool SetOriginalRectDepthBias(Rasterizer& raster,const xdk::RectDepthBias& bias) noexcept {
  if constexpr(requires { raster.DepthBiasAbsolute; }) {
    raster.DepthBias=bias.constant;
    raster.DepthBiasAbsolute=bias.constant!=0.f;
  } else {
    if(bias.constant!=0.f)return false;
    raster.DepthBias=0;
  }
  raster.SlopeScaledDepthBias=bias.slope;
  raster.DepthBiasClamp=0.f;
  return true;
}
template<class Rasterizer>
bool MatchesDepthBiasRepresentation(const Rasterizer& a,const Rasterizer& b) noexcept {
  if constexpr(requires { a.DepthBiasAbsolute; })
    return a.DepthBiasAbsolute==b.DepthBiasAbsolute;
  return true;
}
// Read the original device shadow using the pinned USA XDK register group
// index, not the source's linear offset treated as a GPU register address.
std::optional<Diligent::COMPARISON_FUNCTION> OriginalCompare(
    uint32_t encoded) noexcept {
  using namespace Diligent;
  constexpr std::array<COMPARISON_FUNCTION,8> values{
      COMPARISON_FUNC_NEVER,COMPARISON_FUNC_LESS,COMPARISON_FUNC_EQUAL,
      COMPARISON_FUNC_LESS_EQUAL,COMPARISON_FUNC_GREATER,
      COMPARISON_FUNC_NOT_EQUAL,COMPARISON_FUNC_GREATER_EQUAL,
      COMPARISON_FUNC_ALWAYS};
  return encoded<values.size()?std::optional{values[encoded]}:std::nullopt;
}
Diligent::StencilOpDesc OriginalStencilFace(const native::NativeStencilFace& face) noexcept {
  using namespace Diligent;
  constexpr std::array<STENCIL_OP,8> ops{
      STENCIL_OP_KEEP,STENCIL_OP_ZERO,STENCIL_OP_REPLACE,
      STENCIL_OP_INCR_SAT,STENCIL_OP_DECR_SAT,STENCIL_OP_INVERT,
      STENCIL_OP_INCR_WRAP,STENCIL_OP_DECR_WRAP};
  return {ops[uint32_t(face.fail)],ops[uint32_t(face.depth_fail)],
          ops[uint32_t(face.pass)],*OriginalCompare(uint32_t(face.compare))};
}
std::optional<Diligent::BLEND_FACTOR> OriginalBlend(uint32_t encoded,
                                                   bool alpha) noexcept {
  using namespace Diligent;
  switch(encoded) {
    case 0:return BLEND_FACTOR_ZERO;
    case 1:return BLEND_FACTOR_ONE;
    case 4:if(!alpha)return BLEND_FACTOR_SRC_COLOR;break;
    case 5:if(!alpha)return BLEND_FACTOR_INV_SRC_COLOR;break;
    case 6:return BLEND_FACTOR_SRC_ALPHA;
    case 7:return BLEND_FACTOR_INV_SRC_ALPHA;
    case 8:if(!alpha)return BLEND_FACTOR_DEST_COLOR;break;
    case 9:if(!alpha)return BLEND_FACTOR_INV_DEST_COLOR;break;
    case 10:return BLEND_FACTOR_DEST_ALPHA;
    case 11:return BLEND_FACTOR_INV_DEST_ALPHA;
    case 12:case 14:return BLEND_FACTOR_BLEND_FACTOR;
    case 13:case 15:return BLEND_FACTOR_INV_BLEND_FACTOR;
    case 16:if(!alpha)return BLEND_FACTOR_SRC_ALPHA_SAT;break;
    default:break;
  }
  return {};
}
std::optional<Diligent::BLEND_OPERATION> OriginalBlendOp(
    uint32_t encoded) noexcept {
  using namespace Diligent;
  switch(encoded) {
    case 0:return BLEND_OPERATION_ADD;
    case 1:return BLEND_OPERATION_SUBTRACT;
    case 2:return BLEND_OPERATION_MIN;
    case 3:return BLEND_OPERATION_MAX;
    case 4:return BLEND_OPERATION_REV_SUBTRACT;
    default:return {};
  }
}
}
std::optional<Diligent::GraphicsPipelineDesc> DeriveOriginalXdkGraphicsPipelineState(
    const xdk::OriginalXdkFixedGraphicsState& source,
    const Diligent::GraphicsPipelineDesc& source_proven_attachments,
    bool original_rect_list,uint32_t native_samples) noexcept {
  using namespace Diligent;
  // Ordinary source Draws have no independent host sample-mask override.
  // Do not admit a masked PSO as a certified full-image producer.
  if(!source.original_guest_device ||
     source_proven_attachments.SampleMask!=UINT32_MAX ||
     source_proven_attachments.NumRenderTargets>4u ||
     source_proven_attachments.NumRenderTargets>DILIGENT_MAX_RENDER_TARGETS ||
     (source_proven_attachments.PrimitiveTopology!=PRIMITIVE_TOPOLOGY_TRIANGLE_LIST &&
      source_proven_attachments.PrimitiveTopology!=PRIMITIVE_TOPOLOGY_POINT_LIST &&
      source_proven_attachments.PrimitiveTopology!=PRIMITIVE_TOPOLOGY_LINE_LIST))
    return {};
  auto depth=source.ReadOriginalXenosRegister(0x2200u);
  const auto color=source.ReadOriginalXenosRegister(0x2202u);
  auto raster=source.ReadOriginalXenosRegister(0x2205u);
  const auto samples=xdk::OriginalPipelineSamples(source,native_samples);
  const auto original_depth_rt=source.ReadOriginalXenosRegister(0x2002u);
  const auto clip=source.ReadOriginalXenosRegister(0x2204u);
  if(!depth || !color || !raster || !samples || !original_depth_rt || !clip)
    return {};
  auto depth_state=native::ResolveNativeDepthControl(*depth,source.original_engine_depth_writes);
  if(original_rect_list) {
    if(source_proven_attachments.PrimitiveTopology!=PRIMITIVE_TOPOLOGY_TRIANGLE_LIST)return {};
    *raster=xdk::ReferenceRectRasterWord(*raster);
    depth_state.two_sided=false;
  }
  // A source-proven physical attachment is required for every active
  // slot. Validate formats independently from the captured XDK words.
  // No sparse MRT, gamma, FP10 or other unimplemented formats are inferred.
  std::array<xdk::OriginalColorSlotState,4> slots{};
  for(uint32_t slot=0;slot<source_proven_attachments.NumRenderTargets;++slot) {
    const auto state=xdk::ReadOriginalColorSlotState(source,slot);
    if(!state)return {};
    // Xenos format 1 is gamma-encoded 8:8:8:8, but its physical
    // storage is still linear-format RGBA8_UNORM. The matching PS module
    // applies the original forward PWL transfer before writing this target.
    const auto expected_color=(state->format==0u || state->format==1u) ?
        TEX_FORMAT_RGBA8_UNORM : state->format==7u ?
        TEX_FORMAT_RGBA16_FLOAT : TEX_FORMAT_UNKNOWN;
    if(expected_color==TEX_FORMAT_UNKNOWN ||
       source_proven_attachments.RTVFormats[slot]!=expected_color)
      return {};
    slots[slot]=*state;
  }
  // Authenticate the logical representation before choosing a physical
  // attachment. An inactive depth register may retain unrelated bits.
  const bool float24=((*original_depth_rt>>16u)&1u)!=0u;
  if(source_proven_attachments.DSVFormat!=TEX_FORMAT_UNKNOWN) {
    if(source_proven_attachments.DSVFormat==TEX_FORMAT_D32_FLOAT_S8X24_UINT) {
      if(((depth_state.depth_test || depth_state.stencil_test) && !float24) || !source_proven_attachments.NumRenderTargets)return {};
    } else if(source_proven_attachments.DSVFormat!=TEX_FORMAT_D24_UNORM_S8_UINT || ((depth_state.depth_test || depth_state.stencil_test) && float24))return {};
  }
  if(source_proven_attachments.PrimitiveTopology==PRIMITIVE_TOPOLOGY_LINE_LIST) {
    const auto width=source.ReadOriginalXenosRegister(0x2282u);
    const auto stipple=source.ReadOriginalXenosRegister(0x2283u);
    // Original XDK defaults to last-vertex provoking convention.
    // The line PSO independently requires a fragment module without
    // Flat interpolation, so that first/last provoking is immaterial.
    if(!width || !stipple || !xdk::OriginalDefaultLineRaster(*width,*stipple))return {};
  }
  // Only directly equivalent Xenos states are emitted as a native Vulkan
  // PSO. Alpha test/coverage require faithful source pixel-shader lowering,
  // distinct per-face stencil masks require separate Vulkan state, and
  // polygon offset requires exact Xenos bias conversion.
  const uint32_t polygon_mode=(*raster>>3)&3u;
  const uint32_t polygon_front=(*raster>>5)&7u;
  const uint32_t polygon_back=(*raster>>8)&7u;
  if(!ResolveOriginalScalarAlpha(source) || (*clip&0x3fu) ||
     ((*raster&3u)==3u) ||
     polygon_mode==3u ||
     (polygon_mode==1u && (polygon_front!=2u || polygon_back!=2u)) ||
     (*raster&((original_rect_list?3u:7u)<<11)) || (!original_rect_list && (*raster&(1u<<20))))
    return {};
  if(!source_proven_attachments.NumRenderTargets) {
    const auto mask=source.ReadOriginalXenosRegister(0x2104u);
    if(!mask || *mask || !(depth_state.depth_test || depth_state.stencil_test) || (*color&0x10u) ||
       source_proven_attachments.DSVFormat!=TEX_FORMAT_D24_UNORM_S8_UINT)return {};
    for(const auto format:source_proven_attachments.RTVFormats)
      if(format!=TEX_FORMAT_UNKNOWN)return {};
  } else if(!xdk::ResolveOriginalBlendConstants(source,source_proven_attachments.NumRenderTargets))return {};
  const auto compare=OriginalCompare(uint32_t(depth_state.compare));
  if(!compare)return {};
  auto result=source_proven_attachments;
  result.SmplDesc.Count=static_cast<Uint8>(*samples);
  // Attachments are source-owned by the caller. A depth-enabled original
  // game Draw cannot be represented by an absent Vulkan depth attachment.
  const bool z_enabled=depth_state.depth_test;
  if(z_enabled && result.DSVFormat==TEX_FORMAT_UNKNOWN)return {};
  result.DepthStencilDesc.DepthEnable=z_enabled;
  result.DepthStencilDesc.DepthWriteEnable=z_enabled && depth_state.depth_write;
  result.DepthStencilDesc.DepthFunc=*compare;
  auto& stencil=result.DepthStencilDesc;
  stencil.StencilEnable=depth_state.stencil_test;
  if(stencil.StencilEnable) {
    if(result.DSVFormat!=TEX_FORMAT_D24_UNORM_S8_UINT && result.DSVFormat!=TEX_FORMAT_D32_FLOAT_S8X24_UINT)return {};
    const auto front=source.ReadOriginalXenosRegister(0x210du);
    const auto back=source.ReadOriginalXenosRegister(0x210cu);
    if(!front || !back)return {};
    const bool two_sided=depth_state.two_sided;
    // Diligent exposes a single dynamic reference and shared masks.
    // Preserve independent front/back ops; don't merge distinct masks.
    if(two_sided && ((*front^*back)&0x00ffffffu))return {};
    stencil.StencilReadMask=static_cast<Uint8>(*front>>8u);
    stencil.StencilWriteMask=static_cast<Uint8>(*front>>16u);
    stencil.FrontFace=OriginalStencilFace(depth_state.front);
    stencil.BackFace=two_sided ? OriginalStencilFace(depth_state.back) : stencil.FrontFace;
  }
  if(original_rect_list) {
    const auto bias=xdk::DecodeRectDepthBias(*raster,
        result.DSVFormat==TEX_FORMAT_D24_UNORM_S8_UINT && !(*original_depth_rt&(1u<<16u)),
        source.ReadOriginalXenosRegister(0x2380u),source.ReadOriginalXenosRegister(0x2381u));
    if(!bias)return {};
    if(!SetOriginalRectDepthBias(result.RasterizerDesc,*bias))return {};
  }
  result.RasterizerDesc.FillMode=FILL_MODE_SOLID;
  result.RasterizerDesc.CullMode=(*raster&1u) ? CULL_MODE_FRONT :
      (*raster&2u) ? CULL_MODE_BACK : CULL_MODE_NONE;
  result.RasterizerDesc.FrontCounterClockwise=(*raster&4u)==0u;
  result.BlendDesc.AlphaToCoverageEnable=false;
  result.BlendDesc.IndependentBlendEnable=result.NumRenderTargets>1u;
  for(uint32_t slot=0;slot<result.NumRenderTargets;++slot) {
    const auto& state=slots[slot];
    const uint32_t blend_word=state.blend;
    const uint32_t src_raw=blend_word&31u,dst_raw=(blend_word>>8u)&31u;
    const uint32_t alpha_src_raw=(blend_word>>16u)&31u;
    const uint32_t alpha_dst_raw=(blend_word>>24u)&31u;
    const auto src=OriginalBlend(src_raw,false);
    const auto dst=OriginalBlend(dst_raw,false);
    const auto op=OriginalBlendOp((blend_word>>5u)&7u);
    const auto asrc=OriginalBlend(alpha_src_raw,true);
    const auto adst=OriginalBlend(alpha_dst_raw,true);
    const auto aop=OriginalBlendOp((blend_word>>21u)&7u);
    if(!src || !dst || !op || !asrc || !adst || !aop)return {};
    auto& target=result.BlendDesc.RenderTargets[slot];
    const bool opaque=src_raw==1u && dst_raw==0u &&
        ((blend_word>>5u)&7u)==0u && alpha_src_raw==1u &&
        alpha_dst_raw==0u && ((blend_word>>21u)&7u)==0u;
    target.BlendEnable=!opaque;
    target.LogicOperationEnable=false;
    target.RenderTargetWriteMask=static_cast<COLOR_MASK>(state.component_mask);
    target.SrcBlend=*src;target.DestBlend=*dst;target.BlendOp=*op;
    target.SrcBlendAlpha=*asrc;target.DestBlendAlpha=*adst;
    target.BlendOpAlpha=*aop;
  }
  return result;
}
bool MatchesOriginalXdkGraphicsState(
    const VerifiedOriginalGraphicsPass& original,
    const xdk::OriginalXdkFixedGraphicsState& source) noexcept {
  if(!original.material_pass_verified ||
     !original.original_render_state_verified ||
     !source.original_guest_device)return false;
  const auto derived=DeriveOriginalXdkGraphicsPipelineState(
      source,original.exact_render_state,original.original_rect_list,original.exact_render_state.SmplDesc.Count);
  const auto alpha=ResolveOriginalScalarAlpha(source);
  const auto target_gamma=derived ?
      xdk::ReadOriginalRenderTargetGammaMask(source,derived->NumRenderTargets) :
      std::optional<uint8_t>{};
  if(!derived || !alpha || !target_gamma ||
     *target_gamma!=original.original_render_target_gamma_mask ||
     (alpha->flags && !original.original_scalar_alpha_test_verified))return false;
  if((derived->DSVFormat==Diligent::TEX_FORMAT_D32_FLOAT_S8X24_UINT)!=
     (original.original_depth20e4_mode!=Depth20e4Mode::None))return false;
  if(original.original_depth20e4_mode!=Depth20e4Mode::None &&
     ((derived->SmplDesc.Count>1u)!=IsMultisampleDepth20e4Mode(original.original_depth20e4_mode)))return false;
  if(original.original_rect_list && !original.original_vertex_only) {
    const auto raster=source.ReadOriginalXenosRegister(0x2205u);
    if(!raster || original.original_rect_flat_source!=xdk::RectFlatSource(*raster) ||
       original.original_rect_perspective_disabled!=xdk::RectPerspectiveDisabled(*raster))return false;
  }
  const auto& expected=original.exact_render_state;
  const auto& state=*derived;
  if(expected.SmplDesc.Count!=state.SmplDesc.Count ||
     expected.DepthStencilDesc.DepthEnable!=state.DepthStencilDesc.DepthEnable ||
     expected.DepthStencilDesc.DepthWriteEnable!=
        state.DepthStencilDesc.DepthWriteEnable ||
     expected.DepthStencilDesc.StencilEnable!=state.DepthStencilDesc.StencilEnable ||
     (state.DepthStencilDesc.StencilEnable &&
       (expected.DepthStencilDesc.StencilReadMask!=state.DepthStencilDesc.StencilReadMask ||
        expected.DepthStencilDesc.StencilWriteMask!=state.DepthStencilDesc.StencilWriteMask ||
        !(expected.DepthStencilDesc.FrontFace==state.DepthStencilDesc.FrontFace) ||
        !(expected.DepthStencilDesc.BackFace==state.DepthStencilDesc.BackFace))) ||
     (expected.DepthStencilDesc.DepthEnable &&
       expected.DepthStencilDesc.DepthFunc!=state.DepthStencilDesc.DepthFunc) ||
     (original.original_depth_unbound &&
       (state.DepthStencilDesc.DepthEnable || state.DepthStencilDesc.StencilEnable)) ||
     expected.RasterizerDesc.CullMode!=state.RasterizerDesc.CullMode ||
     expected.RasterizerDesc.FrontCounterClockwise!=
        state.RasterizerDesc.FrontCounterClockwise ||
     expected.RasterizerDesc.FillMode!=state.RasterizerDesc.FillMode ||
     !MatchesDepthBiasRepresentation(expected.RasterizerDesc,state.RasterizerDesc) ||
     expected.RasterizerDesc.DepthBias!=state.RasterizerDesc.DepthBias ||
     expected.RasterizerDesc.SlopeScaledDepthBias!=state.RasterizerDesc.SlopeScaledDepthBias ||
     expected.RasterizerDesc.DepthBiasClamp!=state.RasterizerDesc.DepthBiasClamp ||
     expected.BlendDesc.AlphaToCoverageEnable)
    return false;
  if(expected.BlendDesc.IndependentBlendEnable!=state.BlendDesc.IndependentBlendEnable)
    return false;
  for(uint32_t slot=0;slot<state.NumRenderTargets;++slot) {
    const auto& provided=expected.BlendDesc.RenderTargets[slot];
    const auto& checked=state.BlendDesc.RenderTargets[slot];
    if(provided.BlendEnable!=checked.BlendEnable ||
       provided.RenderTargetWriteMask!=checked.RenderTargetWriteMask ||
       provided.LogicOperationEnable)return false;
    if(checked.BlendEnable &&
       (provided.SrcBlend!=checked.SrcBlend ||
        provided.DestBlend!=checked.DestBlend ||
        provided.BlendOp!=checked.BlendOp ||
        provided.SrcBlendAlpha!=checked.SrcBlendAlpha ||
        provided.DestBlendAlpha!=checked.DestBlendAlpha ||
        provided.BlendOpAlpha!=checked.BlendOpAlpha))return false;
  }
  return true;
}
OriginalVulkanPipeline CreateOriginalVulkanPipeline(
    Diligent::IRenderDevice* device,
    DiligentAotShaderModules& shaders,
    const aot::ShaderBank& bank,
    const aot::EffectCatalog& original_effects,
    const VerifiedOriginalGraphicsPass& pass,float rect_depth_bias_scale) {
  if(pass.original_vertex_only) {
    if(pass.original_depth20e4_mode!=Depth20e4Mode::None)
      throw std::invalid_argument("20e4 vertex-only raster lowering not established");
    const auto& source=*pass.original_vertex_only;
    if(!source.identities || !pass.material_pass_verified ||
       !pass.original_render_state_verified || !pass.original_host_vertex_layout_verified ||
       !pass.original_runtime_draw_verified || source.frame!=pass.original_runtime_frame ||
       pass.original_effect_hash || pass.original_pass_index!=0 ||
       pass.original_pixel_shader_sha256!=aot::Digest{} ||
       !MatchesOriginalXdkGraphicsState(pass,source.fixed) ||
       aot::ResolveOriginalLiveXdkShaderSource(*source.identities,source.witness,
         source.live.original_vs_guest_object,aot::Stage::Vertex,source.frame,source.ordinal)
         !=std::optional<aot::Digest>{pass.original_vertex_shader_sha256})
      throw std::invalid_argument("Invalid original vertex-only material proof");
    auto graphics=pass.exact_render_state;
    graphics.InputLayout.NumElements=static_cast<Diligent::Uint32>(pass.exact_host_input_layout.size());
    graphics.InputLayout.LayoutElements=pass.exact_host_input_layout.data();
    return CreateOriginalVertexOnlyVulkanPipeline(device,shaders,bank,*source.identities,
        source.witness,source.live,source.fixed,source.frame,source.ordinal,graphics,pass.original_rect_list,rect_depth_bias_scale);
  }
  if(!device || device->GetDeviceInfo().Type != Diligent::RENDER_DEVICE_TYPE_VULKAN ||
     !pass.original_effect_hash || pass.original_pass_index==UINT32_MAX ||
     !pass.material_pass_verified || !pass.original_render_state_verified ||
     !pass.original_host_vertex_layout_verified ||
     pass.exact_host_input_layout.empty() ||
     pass.exact_host_input_layout.size()>DILIGENT_MAX_LAYOUT_ELEMENTS)
    throw std::invalid_argument("Original EoR Vulkan pass ownership/vertex layout unresolved");
  // Only this exact proven shader pair must be compiled: other original
  // effects must not block the first real independent native Vulkan scene.
  if(!bank.size() ||
     original_effects.ShaderCount()!=bank.expected() ||
     !original_effects.HasPair(pass.original_effect_hash,pass.original_pass_index,
                               pass.original_vertex_shader_sha256,
                               pass.original_pixel_shader_sha256))
    throw std::invalid_argument("Original EoR Vulkan PSO has no verified effect/shader pairing");
  const auto& state=pass.exact_render_state;
  if(pass.original_depth20e4_mode!=Depth20e4Mode::None &&
     (state.DSVFormat!=Diligent::TEX_FORMAT_D32_FLOAT_S8X24_UINT ||
      (IsMultisampleDepth20e4Mode(pass.original_depth20e4_mode) ?
        (state.SmplDesc.Count!=2u && state.SmplDesc.Count!=4u) : state.SmplDesc.Count!=1u) ||
      state.RasterizerDesc.DepthBias!=0 ||
      state.RasterizerDesc.SlopeScaledDepthBias!=0.f))
    throw std::invalid_argument("20e4 shader requires matching sample mode, source-proven float depth and no unhandled bias");
  if((state.NumRenderTargets==0)!=bool(pass.original_detached_depth_owner) ||
     (!state.NumRenderTargets && (!pass.original_runtime_draw_verified || pass.original_color_owner ||
      pass.original_depth_unbound || state.DSVFormat!=Diligent::TEX_FORMAT_D24_UNORM_S8_UINT ||
      (!state.DepthStencilDesc.DepthEnable && !state.DepthStencilDesc.StencilEnable))) ||
     state.NumRenderTargets>DILIGENT_MAX_RENDER_TARGETS ||
     (pass.original_depth_unbound!=(state.DSVFormat==Diligent::TEX_FORMAT_UNKNOWN)) ||
     (pass.original_depth_unbound &&
      (state.DepthStencilDesc.DepthEnable || state.DepthStencilDesc.DepthWriteEnable ||
       state.DepthStencilDesc.StencilEnable)) ||
     (state.SmplDesc.Count!=1 && state.SmplDesc.Count!=2 &&
      state.SmplDesc.Count!=4 && state.SmplDesc.Count!=8) ||
     (state.PrimitiveTopology!=Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST &&
      state.PrimitiveTopology!=Diligent::PRIMITIVE_TOPOLOGY_POINT_LIST &&
      state.PrimitiveTopology!=Diligent::PRIMITIVE_TOPOLOGY_LINE_LIST))
    throw std::invalid_argument("Original EoR color/depth/MSAA/primitive contract unverified");
  for(uint32_t i=0;i<state.NumRenderTargets;++i)
    if(state.RTVFormats[i]==Diligent::TEX_FORMAT_UNKNOWN)
      throw std::invalid_argument("Original EoR pass render-target format unknown");
  // Explicitly reject input layout indices the current GPU API cannot use.
  for(const auto& a:pass.exact_host_input_layout)
    if(a.NumComponents<1 || a.NumComponents>4 || a.BufferSlot>15 ||
       a.ValueType==Diligent::VT_UNDEFINED)
      throw std::invalid_argument("Original EoR host vertex semantic invalid");
  if(state.PrimitiveTopology==Diligent::PRIMITIVE_TOPOLOGY_LINE_LIST) {
    const auto* fragment=bank.Find(pass.original_pixel_shader_sha256,aot::Stage::Pixel);
    if(!pass.original_runtime_draw_verified || !fragment ||
       !aot::OriginalLineFragmentInterpolationIndependent(fragment->spirv))
      throw std::invalid_argument("Line pipeline requires original transient Draw and provoking-independent fragment interpolation");
  }
  if(state.PrimitiveTopology==Diligent::PRIMITIVE_TOPOLOGY_POINT_LIST) {
    const auto* program=bank.Find(pass.original_vertex_shader_sha256,aot::Stage::Vertex);
    if(!pass.original_runtime_draw_verified || !program ||
       !aot::HasOriginalPointSizeOutput(program->spirv))
      throw std::invalid_argument("Point pipeline requires original scalar PointSize output");
  }
  // The actual per-draw RB_COLOR_MASK and original shader interface
  // are checked together in frame preflight, including reused PSOs.
  // Shader outputs without a corresponding attachment are discarded
  // by Vulkan; their mere presence is not an unsupported MRT bind.
  const auto* fragment=bank.Find(pass.original_pixel_shader_sha256,aot::Stage::Pixel);
  if(!fragment)throw std::invalid_argument("Original EoR fragment missing");
  const auto mode=ResolveDepth20e4ShaderMode(
      EffectiveDepth20e4ShaderMode(pass.original_depth20e4_mode,state.DepthStencilDesc.DepthEnable),fragment->spirv);
  if(!mode)throw std::invalid_argument("Original EoR depth mode unavailable");
  const bool implicit_sample=*mode==Depth20e4Mode::NearestEvenImplicitMSAA;
  if(implicit_sample && (state.SmplDesc.Count!=4u || !pass.original_unit_depth_viewport_verified ||
       pass.original_rect_list || state.PrimitiveTopology!=Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST))
    throw std::invalid_argument("Unverified implicit D24FS8 sample raster contract");
  auto* vertex=shaders.GetOrCreate(bank,pass.original_vertex_shader_sha256,aot::Stage::Vertex,0,false,false,
      implicit_sample?*mode:Depth20e4Mode::None);
  auto* pixel=shaders.GetOrCreate(bank,pass.original_pixel_shader_sha256,aot::Stage::Pixel,
      pass.original_xbox_cube_gamma_mask,pass.original_rect_list,
      pass.original_rect_perspective_disabled,*mode,pass.original_render_target_gamma_mask);
  if(!vertex || !pixel)
    throw std::logic_error("Original EoR Vulkan shader module missing");
  auto graphics=state;
  if(!SelectPhysicalPipelineDepth(device,graphics))
    throw std::runtime_error("Vulkan depth/stencil attachment format unsupported");
  if(pass.original_rect_list) {
    const auto slope=xdk::ScaleRectDepthBiasSlope(graphics.RasterizerDesc.SlopeScaledDepthBias,rect_depth_bias_scale);
    if(!slope || (graphics.RasterizerDesc.DepthBias &&
        graphics.DSVFormat!=Diligent::TEX_FORMAT_D24_UNORM_S8_UINT &&
        graphics.DSVFormat!=Diligent::TEX_FORMAT_D32_FLOAT_S8X24_UINT))
      throw std::invalid_argument("RECTLIST depth bias incompatible with host depth format or scale");
    graphics.RasterizerDesc.SlopeScaledDepthBias=*slope;
  }
  // XDK always clips against the source viewport. MapOriginalRasterWindow
  // additionally intersects the source scissor only when the game enables it.
  graphics.RasterizerDesc.ScissorEnable=true;
  // Font attributes are uploaded in separate arrays of float4. An
  // automatic stride for FLOAT3/FLOAT2 would advance by 12/8 bytes on
  // Vulkan, fetching part of the preceding glyph vertex on every step.
  auto layout=pass.exact_host_input_layout;
  if(pass.original_dynamic_font_vertex_layout_verified) {
    for(auto& element:layout) {
      if(element.Stride!=Diligent::LAYOUT_ELEMENT_AUTO_STRIDE && element.Stride!=16)
        throw std::invalid_argument("EFont upload requires a float4 stride");
      element.Stride=16;
    }
  }
  graphics.InputLayout.NumElements=
      static_cast<Diligent::Uint32>(pass.exact_host_input_layout.size());
  graphics.InputLayout.LayoutElements=layout.data();
  Diligent::IShader* geometry=nullptr;
  if(pass.original_rect_list) {
    const auto* v=bank.Find(pass.original_vertex_shader_sha256,aot::Stage::Vertex);
    const auto* p=bank.Find(pass.original_pixel_shader_sha256,aot::Stage::Pixel);
    if(!pass.original_runtime_draw_verified || !pass.original_runtime_frame ||
       pass.original_dynamic_font_vertex_layout_verified ||
       graphics.PrimitiveTopology!=Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST ||
       graphics.RasterizerDesc.FillMode!=Diligent::FILL_MODE_SOLID ||
       !v || !p)
      throw std::invalid_argument("Unverified original RECTLIST pipeline");
    const auto signature=aot::ResolveRectSmoothInterface(v->spirv,p->spirv,
        pass.original_rect_flat_source,true,true);
    if(!signature)throw std::invalid_argument("Original RECTLIST smooth stage signature unsupported");
    geometry=shaders.GetRectGeometry(*signature);
    // Reference nonpolygonal RECTLIST policy (Xenia draw_util.h).
    // Preserve the captured state for MatchesOriginalXdkGraphicsState,
    // but do not cull the generated strip by its arbitrary winding.
    graphics.RasterizerDesc.CullMode=Diligent::CULL_MODE_NONE;
    graphics.DepthStencilDesc.BackFace=graphics.DepthStencilDesc.FrontFace;
  }
  OriginalVulkanPipeline out{};
  shaders.CreateOrReuseOriginalGraphicsPipeline(vertex,pixel,graphics,&out.pipeline,geometry);
  if(!out.pipeline)
    throw std::runtime_error("Vulkan rejected original EoR source-verified PSO");
  out.pipeline->CreateShaderResourceBinding(&out.bindings, true);
  if(!out.bindings)
    throw std::runtime_error("Vulkan rejected original EoR PSO shader resource layout");
  return out;
}
OriginalVulkanPipeline CreateOriginalVertexOnlyVulkanPipeline(
    Diligent::IRenderDevice* device,DiligentAotShaderModules& shaders,
    const aot::ShaderBank& bank,const aot::OriginalVirtualShaderIdentity& identities,
    const aot::OriginalLiveXdkShaderHeaderWitness& witness,
    const xdk::OriginalVsMatrices& live,const xdk::OriginalXdkFixedGraphicsState& fixed,
    uint64_t frame,uint32_t ordinal,const Diligent::GraphicsPipelineDesc& attachments,
    bool original_rect_list,float rect_depth_bias_scale) {
  using namespace Diligent;
  if(!device || device->GetDeviceInfo().Type!=RENDER_DEVICE_TYPE_VULKAN ||
     !live.original_guest_device || fixed.original_guest_device!=live.original_guest_device)
    throw std::invalid_argument("Original vertex-only device identity unavailable");
  const auto mask=fixed.ReadOriginalXenosRegister(0x2104u);
  const auto depth=fixed.ReadOriginalXenosRegister(0x2200u);
  const auto color=fixed.ReadOriginalXenosRegister(0x2202u);
  if((!attachments.NumRenderTargets)!=xdk::HasOriginalDepthOnlyAttachments(live) ||
     !mask || !depth || !color ||
     !xdk::IsOriginalVertexOnlyStage(xdk::ClassifyOriginalPixelStage(
       live.original_vs_guest_object,live.original_ps_guest_object,
       live.original_depth_guest_object,*mask,*depth,*color)))
    throw std::invalid_argument("Original Draw is not a verified vertex-only pass");
  const auto digest=aot::ResolveOriginalLiveXdkShaderSource(identities,witness,
      live.original_vs_guest_object,aot::Stage::Vertex,frame,ordinal);
  auto graphics=DeriveOriginalXdkGraphicsPipelineState(fixed,attachments,original_rect_list,attachments.SmplDesc.Count);
  if(!digest || !graphics || !graphics->InputLayout.NumElements ||
     !graphics->InputLayout.LayoutElements)
    throw std::invalid_argument("Original vertex-only source or attachment state unavailable");
  const auto* program=bank.Find(*digest,aot::Stage::Vertex);
  if(!program || (graphics->PrimitiveTopology==PRIMITIVE_TOPOLOGY_POINT_LIST &&
                 !aot::HasOriginalPointSizeOutput(program->spirv)))
    throw std::invalid_argument("Original vertex-only SPIR-V unavailable");
  auto* vertex=shaders.GetOrCreate(bank,*digest,aot::Stage::Vertex);
  if(!vertex)throw std::runtime_error("Original vertex-only module unavailable");
  if(!SelectPhysicalPipelineDepth(device,*graphics))
    throw std::runtime_error("Vulkan vertex-only depth/stencil attachment format unsupported");
  if(original_rect_list) {
    const auto slope=xdk::ScaleRectDepthBiasSlope(graphics->RasterizerDesc.SlopeScaledDepthBias,rect_depth_bias_scale);
    if(!slope || (graphics->RasterizerDesc.DepthBias &&
        graphics->DSVFormat!=TEX_FORMAT_D24_UNORM_S8_UINT &&
        graphics->DSVFormat!=TEX_FORMAT_D32_FLOAT_S8X24_UINT))
      throw std::invalid_argument("Vertex-only RECTLIST depth bias incompatible with host depth format or scale");
    graphics->RasterizerDesc.SlopeScaledDepthBias=*slope;
  }
  graphics->RasterizerDesc.ScissorEnable=true;
  OriginalVulkanPipeline out{};
  Diligent::IShader* geometry=nullptr;
  if(original_rect_list) {
    if(graphics->PrimitiveTopology!=PRIMITIVE_TOPOLOGY_TRIANGLE_LIST ||
       graphics->RasterizerDesc.FillMode!=FILL_MODE_SOLID)
      throw std::invalid_argument("Original vertex-only RECTLIST raster proof unsupported");
    const auto signature=aot::ResolveRectVertexOnlyInterface(program->spirv);
    if(!signature)throw std::invalid_argument("Original vertex-only RECTLIST interface unsupported");
    geometry=shaders.GetRectGeometry(*signature);
    graphics->RasterizerDesc.CullMode=CULL_MODE_NONE;
    graphics->DepthStencilDesc.BackFace=graphics->DepthStencilDesc.FrontFace;
  }
  shaders.CreateOrReuseOriginalGraphicsPipeline(vertex,nullptr,*graphics,&out.pipeline,geometry);
  if(!out.pipeline)throw std::runtime_error("Vulkan rejected original vertex-only PSO");
  out.pipeline->CreateShaderResourceBinding(&out.bindings,true);
  if(!out.bindings)throw std::runtime_error("Vulkan rejected vertex-only resource binding");
  return out;
}
} // namespace hulk::eor::gpu
