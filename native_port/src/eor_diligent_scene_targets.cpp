#include "eor_diligent_scene_targets.h"
#include "eor_diligent_original_pipeline.h"
#include "eor_diligent_native_transfer.h"
#include "eor_vulkan_color_transfer.h"
#include "eor_physical_depth_attachment.h"
#include "eor_depth20e4.h"
#include "eor_spirv_depth20e4_resolve.h"
#include "eor_spirv_cube_gamma.h"
#include "volk.h"
#include "RenderDeviceVk.h"
#include "DeviceContextVk.h"
#include "RenderPass.h"
#include "Framebuffer.h"
#include "RenderDevice.h"
#include "DeviceContext.h"
#include "PipelineState.h"
#include "Shader.h"
#include "ShaderResourceBinding.h"
#include "Buffer.h"
#include "eor_native_sample_relayout_spirv.h"
#include "Texture.h"
#include "TextureView.h"
#include "RefCntAutoPtr.hpp"
#include <algorithm>
#include <tuple>
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>
namespace hulk::eor::gpu {
namespace {
Diligent::TEXTURE_FORMAT Color(NativeColorFormat format) {
  return XenosRenderTargetTextureFormat(XenosColorEncodingFromNative(format));
}
Diligent::TEXTURE_FORMAT Depth(NativeDepthFormat format) {
  switch (format) {
    case NativeDepthFormat::D24S8: return Diligent::TEX_FORMAT_D24_UNORM_S8_UINT;
    case NativeDepthFormat::D24FS8: return Diligent::TEX_FORMAT_D32_FLOAT_S8X24_UINT;
    case NativeDepthFormat::D32Float: return Diligent::TEX_FORMAT_D32_FLOAT;
    default: return Diligent::TEX_FORMAT_UNKNOWN;
  }
}
bool Same(native::Size a,native::Size b) { return a.width==b.width && a.height==b.height; }

}
struct DiligentSceneTargets::State {
  State(Diligent::IRenderDevice* d,Diligent::IDeviceContext* c):device(d),context(c){}
  Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device;
  Diligent::RefCntAutoPtr<Diligent::IDeviceContext> context;
  Diligent::RefCntAutoPtr<Diligent::ITexture> color,depth,resolved;
  VulkanColorTransfer gamma_transfer;
  bool gamma_transfer_ready=false;
  std::map<uint32_t,Diligent::RefCntAutoPtr<Diligent::ITexture>> colors,depths,intermediates;
  std::set<uint32_t> completed_intermediates;
  std::map<uint32_t,Diligent::RefCntAutoPtr<Diligent::ITextureView>> depth_resolve_views,blue_first_views;
  std::map<uint32_t,OriginalClearCoverage> intermediate_coverage;
  uint32_t active_color=0,active_depth=0;
  std::set<uint32_t> completed_color_relayouts,completed_depth_relayouts;
  using RelayoutKey=std::tuple<bool,Diligent::TEXTURE_FORMAT,uint32_t,uint32_t>;
  struct RelayoutPipeline {
    Diligent::RefCntAutoPtr<Diligent::IPipelineState> pipeline;
  };
  Diligent::RefCntAutoPtr<Diligent::IShader> relayout_vs;
  Diligent::RefCntAutoPtr<Diligent::IPipelineState> float24_resolve_pipeline;
  decltype(intermediates) float24_decode_targets;
  bool PrepareFloat24ResolvePipeline();
  bool DecodeFloat24Resolve(uint32_t owner,Diligent::ITexture* source);
  std::map<RelayoutKey,RelayoutPipeline> relayout_pipelines;
  bool Relayout(Diligent::ITexture* source,Diligent::ITexture* destination,bool depth);
  using StencilRelayoutKey=std::tuple<Diligent::TEXTURE_FORMAT,uint32_t,uint32_t,uint32_t>;
  std::map<StencilRelayoutKey,RelayoutPipeline> stencil_relayout_pipelines;
  std::array<Diligent::RefCntAutoPtr<Diligent::IBuffer>,8> stencil_masks;
  bool RelayoutStencil(Diligent::ITexture* source,Diligent::ITexture* destination);
  Diligent::RefCntAutoPtr<Diligent::IDeviceContextVk> vk_context;
  PFN_vkCmdClearAttachments clear_attachments=nullptr;
  using PassKey=std::tuple<Diligent::TEXTURE_FORMAT,Diligent::TEXTURE_FORMAT,Diligent::Uint8>;
  std::map<PassKey,Diligent::RefCntAutoPtr<Diligent::IRenderPass>> clear_passes;
  // The guest IDs name fixed native textures until Prepare replaces the graph.
  std::map<std::pair<uint32_t,uint32_t>,Diligent::RefCntAutoPtr<Diligent::IFramebuffer>> clear_frames;
  Diligent::IFramebuffer* ClearFramebuffer(Diligent::ITextureView* rtv,Diligent::ITextureView* dsv);
  bool ClearRectangle(const xdk::OriginalXdkClearF& source,Diligent::ITextureView* rtv,
                      Diligent::ITextureView* dsv,const VkClearRect& rect);
  native::Size physical{},original{};
  VerifiedSceneFormat formats{};
  std::optional<OriginalOpenTargetPlan> open_plan;
  uint32_t samples=0;
  bool prepared=false, bound=false, depth_bound=false, ready=false;
  bool mrt_bound=false;
  // Logical per-Draw scope is separate from the retained physical MRT.
  uint32_t physical_mrt_count=0;
  std::array<uint32_t,4> physical_mrt_owners{};
};
bool DiligentSceneTargets::State::PrepareFloat24ResolvePipeline() {
  using namespace Diligent;
  if(float24_resolve_pipeline)return true;
  const auto shader=[&](const uint32_t* words,size_t bytes,SHADER_TYPE stage) {
    ShaderCreateInfo ci{};ci.Desc.Name="EoR 20e4 depth Resolve";
    ci.Desc.ShaderType=stage;ci.Desc.UseCombinedTextureSamplers=false;
    ci.EntryPoint="main";ci.ByteCode=words;ci.ByteCodeSize=bytes;
    RefCntAutoPtr<IShader> result;device->CreateShader(ci,&result);
    if(result && result->GetStatus(true)!=SHADER_STATUS_READY)result.Release();
    return result;
  };
  if(!relayout_vs)relayout_vs=shader(relayout::kRelayoutVS,sizeof(relayout::kRelayoutVS),SHADER_TYPE_VERTEX);
  const auto code=BuildDepth20e4ResolveSpirv();
  auto ps=shader(code.data(),code.size()*sizeof(uint32_t),SHADER_TYPE_PIXEL);
  if(!relayout_vs || !ps)return false;
  GraphicsPipelineStateCreateInfo ci{};
  ci.PSODesc.Name="EoR native float24 Resolve decode";
  ci.PSODesc.PipelineType=PIPELINE_TYPE_GRAPHICS;
  ci.PSODesc.ResourceLayout.DefaultVariableType=SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
  ci.pVS=relayout_vs;ci.pPS=ps;
  auto& g=ci.GraphicsPipeline;
  g.PrimitiveTopology=PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  g.RasterizerDesc.CullMode=CULL_MODE_NONE;g.RasterizerDesc.ScissorEnable=true;
  g.DepthStencilDesc.DepthEnable=false;g.DepthStencilDesc.DepthWriteEnable=false;
  g.DepthStencilDesc.StencilEnable=false;
  g.NumRenderTargets=1;g.RTVFormats[0]=TEX_FORMAT_R32_FLOAT;g.SmplDesc.Count=1;
  RefCntAutoPtr<IPipelineState> pso;device->CreateGraphicsPipelineState(ci,&pso);
  if(!pso || pso->GetStatus(true)!=PIPELINE_STATE_STATUS_READY)return false;
  float24_resolve_pipeline=std::move(pso);
  return true;
}
bool DiligentSceneTargets::State::DecodeFloat24Resolve(uint32_t owner,Diligent::ITexture* source) {
  using namespace Diligent;
  const auto found=float24_decode_targets.find(owner);
  if(!float24_resolve_pipeline || !source || found==float24_decode_targets.end() || !found->second)return false;
  const auto& a=source->GetDesc();const auto& b=found->second->GetDesc();
  if(a.Format!=TEX_FORMAT_D32_FLOAT_S8X24_UINT || b.Format!=TEX_FORMAT_R32_FLOAT ||
     a.Width!=b.Width || a.Height!=b.Height || a.SampleCount!=1u || b.SampleCount!=1u)return false;
  TextureViewDesc vd{};vd.ViewType=TEXTURE_VIEW_SHADER_RESOURCE;vd.Format=TEX_FORMAT_R32_FLOAT_X8X24_TYPELESS;
  RefCntAutoPtr<ITextureView> srv;source->CreateView(vd,&srv);
  auto* rtv=found->second->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
  RefCntAutoPtr<IShaderResourceBinding> binding;
  float24_resolve_pipeline->CreateShaderResourceBinding(&binding,true);
  auto* var=binding?binding->GetVariableByName(SHADER_TYPE_PIXEL,"Source"):nullptr;
  if(!srv || !rtv || !var)return false;
  var->Set(srv);
  context->SetRenderTargets(1,&rtv,nullptr,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  const Viewport vp{0,0,float(b.Width),float(b.Height),0,1};
  const Rect sc{0,0,int(b.Width),int(b.Height)};
  context->SetViewports(1,&vp,b.Width,b.Height);context->SetScissorRects(1,&sc,b.Width,b.Height);
  context->SetPipelineState(float24_resolve_pipeline);
  context->CommitShaderResources(binding,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  context->Draw(DrawAttribs{3,DRAW_FLAG_NONE});
  context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
  return true;
}
Diligent::IFramebuffer* DiligentSceneTargets::State::ClearFramebuffer(
    Diligent::ITextureView* rtv,Diligent::ITextureView* dsv) {
  using namespace Diligent;
  const auto owners=std::make_pair(rtv?active_color:0u,dsv?active_depth:0u);
  if(auto found=clear_frames.find(owners);found!=clear_frames.end())return found->second;
  const auto samples=static_cast<Uint8>((rtv?rtv:dsv)->GetTexture()->GetDesc().SampleCount);
  const PassKey key{rtv?rtv->GetDesc().Format:TEX_FORMAT_UNKNOWN,
                    dsv?dsv->GetDesc().Format:TEX_FORMAT_UNKNOWN,samples};
  auto pass=clear_passes.find(key);
  if(pass==clear_passes.end()) {
    RenderPassAttachmentDesc attachments[2];
    AttachmentReference color_ref{0,RESOURCE_STATE_RENDER_TARGET};
    AttachmentReference depth_ref{rtv?1u:0u,RESOURCE_STATE_DEPTH_WRITE};
    SubpassDesc subpass;
    auto add=[&](ITextureView* view,const AttachmentReference& ref) {
      auto& a=attachments[ref.AttachmentIndex];
      a.Format=view->GetDesc().Format;
      a.SampleCount=samples;
      a.InitialState=a.FinalState=ref.State;
      // A rectangular ClearF preserves every pixel outside its rectangle
      // and the other depth/stencil aspect. Make preservation explicit;
      // never rely on API defaults for a partial clear render pass.
      a.LoadOp=ATTACHMENT_LOAD_OP_LOAD;
      a.StoreOp=ATTACHMENT_STORE_OP_STORE;
      if(view==dsv) {
        a.StencilLoadOp=ATTACHMENT_LOAD_OP_LOAD;
        a.StencilStoreOp=ATTACHMENT_STORE_OP_STORE;
      }
    };
    if(rtv) {
      add(rtv,color_ref);
      subpass.RenderTargetAttachmentCount=1;
      subpass.pRenderTargetAttachments=&color_ref;
    }
    if(dsv) {
      add(dsv,depth_ref);
      subpass.pDepthStencilAttachment=&depth_ref;
    }
    const auto stages=PIPELINE_STAGE_FLAG_RENDER_TARGET | PIPELINE_STAGE_FLAG_EARLY_FRAGMENT_TESTS |
                      PIPELINE_STAGE_FLAG_LATE_FRAGMENT_TESTS;
    const auto accesses=ACCESS_FLAG_RENDER_TARGET_READ | ACCESS_FLAG_RENDER_TARGET_WRITE |
                        ACCESS_FLAG_DEPTH_STENCIL_READ | ACCESS_FLAG_DEPTH_STENCIL_WRITE;
    const SubpassDependencyDesc deps[]={{SUBPASS_EXTERNAL,0,stages,stages,accesses,accesses},
                                        {0,SUBPASS_EXTERNAL,stages,stages,accesses,accesses}};
    RenderPassDesc desc;
    desc.Name="EoR rectangular ClearF";
    desc.AttachmentCount=(rtv?1u:0u)+(dsv?1u:0u);
    desc.pAttachments=attachments;
    desc.SubpassCount=1;
    desc.pSubpasses=&subpass;
    desc.DependencyCount=2;
    desc.pDependencies=deps;
    RefCntAutoPtr<IRenderPass> created;
    device->CreateRenderPass(desc,&created);
    if(!created)return nullptr;
    pass=clear_passes.emplace(key,std::move(created)).first;
  }
  ITextureView* views[]={rtv?rtv:dsv,dsv};
  FramebufferDesc desc;
  desc.Name="EoR rectangular ClearF attachments";
  desc.pRenderPass=pass->second;
  desc.AttachmentCount=pass->second->GetDesc().AttachmentCount;
  desc.ppAttachments=views;
  RefCntAutoPtr<IFramebuffer> framebuffer;
  device->CreateFramebuffer(desc,&framebuffer);
  if(!framebuffer)return nullptr;
  return clear_frames.emplace(owners,std::move(framebuffer)).first->second;
}
bool DiligentSceneTargets::State::ClearRectangle(const xdk::OriginalXdkClearF& source,
    Diligent::ITextureView* rtv,Diligent::ITextureView* dsv,const VkClearRect& rect) {
  using namespace Diligent;
  if(!clear_attachments) {
    RefCntAutoPtr<IRenderDeviceVk> vk_device(device,IID_RenderDeviceVk);
    vk_context=RefCntAutoPtr<IDeviceContextVk>(context,IID_DeviceContextVk);
    if(!vk_device || !vk_context || !vkGetInstanceProcAddr)return false;
    const auto get_device=reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        vkGetInstanceProcAddr(vk_device->GetVkInstance(),"vkGetDeviceProcAddr"));
    if(!get_device)return false;
    clear_attachments=reinterpret_cast<PFN_vkCmdClearAttachments>(
        get_device(vk_device->GetVkDevice(),"vkCmdClearAttachments"));
    if(!clear_attachments)return false;
  }
  auto* framebuffer=ClearFramebuffer(rtv,dsv);
  if(!framebuffer)return false;
  VkClearAttachment attachments[2]{};
  uint32_t count=0;
  if(rtv) {
    auto& a=attachments[count++];
    a.aspectMask=VK_IMAGE_ASPECT_COLOR_BIT;
    std::copy(source.color.begin(),source.color.end(),a.clearValue.color.float32);
  }
  if(dsv) {
    auto& a=attachments[count++];
    if(source.flags&0x10u)a.aspectMask|=VK_IMAGE_ASPECT_DEPTH_BIT;
    if(source.flags&0x20u)a.aspectMask|=VK_IMAGE_ASPECT_STENCIL_BIT;
    a.clearValue.depthStencil={source.depth,source.stencil};
  }
  BeginRenderPassAttribs begin;
  begin.pRenderPass=framebuffer->GetDesc().pRenderPass;
  begin.pFramebuffer=framebuffer;
  begin.StateTransitionMode=RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
  context->BeginRenderPass(begin);
  const auto commands=vk_context->GetVkCommandBuffer();
  if(commands)clear_attachments(commands,count,attachments,1,&rect);
  context->EndRenderPass();
  return commands!=VK_NULL_HANDLE;
}
// GPU-side attachment relayout, without reading back, averaging samples
// or reconstructing a guest memory allocation. Fixed sample masks select
// each of four destination samples without requiring sample-rate shading.
bool DiligentSceneTargets::State::Relayout(Diligent::ITexture* source,
    Diligent::ITexture* destination,bool depth_transfer) {
  using namespace Diligent;
  if(!source || !destination || source==destination)return false;
  const auto& a=source->GetDesc();const auto& b=destination->GetDesc();
  const bool to_four=a.SampleCount==1u && b.SampleCount==4u &&
      MatchesNativeFourSampleGrid({a.Width,a.Height},{b.Width,b.Height});
  const bool to_single=a.SampleCount==4u && b.SampleCount==1u &&
      MatchesNativeFourSampleGrid({b.Width,b.Height},{a.Width,a.Height});
  const bool padded=to_four && NeedsNativeSampleEdgePadding({a.Width,a.Height});
  if((!to_four && !to_single) ||
     a.MipLevels!=1u || b.MipLevels!=1u || a.ArraySize!=1u || b.ArraySize!=1u ||
     !(a.BindFlags&BIND_SHADER_RESOURCE))return false;
  RefCntAutoPtr<ITextureView> depth_srv;
  ITextureView* srv=nullptr;
  if(depth_transfer) {
    TextureViewDesc view{};
    view.ViewType=TEXTURE_VIEW_SHADER_RESOURCE;
    if(!SupportsPhysicalDepthStencilRelayout(a.Format,b.Format) ||
       !(b.BindFlags&BIND_DEPTH_STENCIL))return false;
    view.Format=GetPhysicalDepthStencilAspectViews(a.Format).depth;
    source->CreateView(view,&depth_srv);
    srv=depth_srv.RawPtr();
  } else {
    const bool rgba8=a.Format==TEX_FORMAT_RGBA8_UNORM && b.Format==TEX_FORMAT_RGBA8_UNORM;
    const bool gamma16=a.Format==TEX_FORMAT_RGBA16_UNORM && b.Format==TEX_FORMAT_RGBA16_UNORM;
    if((!rgba8 && !gamma16) || !(b.BindFlags&BIND_RENDER_TARGET))return false;
    srv=source->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
  }
  auto* target=destination->GetDefaultView(depth_transfer?TEXTURE_VIEW_DEPTH_STENCIL:TEXTURE_VIEW_RENDER_TARGET);
  if(!srv || !target)return false;
  const auto shader=[&](const uint32_t* words,size_t bytes,SHADER_TYPE stage) {
    ShaderCreateInfo ci{};
    ci.Desc.Name="EoR native sample relayout";
    ci.Desc.ShaderType=stage;ci.Desc.UseCombinedTextureSamplers=false;
    ci.EntryPoint="main";ci.ByteCode=words;ci.ByteCodeSize=bytes;
    RefCntAutoPtr<IShader> result;
    device->CreateShader(ci,&result);
    if(result && result->GetStatus(true)!=SHADER_STATUS_READY)result.Release();
    return result;
  };
  if(!relayout_vs)relayout_vs=shader(relayout::kRelayoutVS,sizeof(relayout::kRelayoutVS),SHADER_TYPE_VERTEX);
  if(!relayout_vs)return false;
  const std::pair<const uint32_t*,size_t> color_modules[]={
    {relayout::kColorToFour0,sizeof(relayout::kColorToFour0)},
    {relayout::kColorToFour1,sizeof(relayout::kColorToFour1)},
    {relayout::kColorToFour2,sizeof(relayout::kColorToFour2)},
    {relayout::kColorToFour3,sizeof(relayout::kColorToFour3)},
    {relayout::kColorToSingle,sizeof(relayout::kColorToSingle)},
    {relayout::kColorToFourPadded0,sizeof(relayout::kColorToFourPadded0)},
    {relayout::kColorToFourPadded1,sizeof(relayout::kColorToFourPadded1)},
    {relayout::kColorToFourPadded2,sizeof(relayout::kColorToFourPadded2)},
    {relayout::kColorToFourPadded3,sizeof(relayout::kColorToFourPadded3)}};
  const std::pair<const uint32_t*,size_t> depth_modules[]={
    {relayout::kDepthToFour0,sizeof(relayout::kDepthToFour0)},
    {relayout::kDepthToFour1,sizeof(relayout::kDepthToFour1)},
    {relayout::kDepthToFour2,sizeof(relayout::kDepthToFour2)},
    {relayout::kDepthToFour3,sizeof(relayout::kDepthToFour3)},
    {relayout::kDepthToSingle,sizeof(relayout::kDepthToSingle)},
    {relayout::kDepthToFourPadded0,sizeof(relayout::kDepthToFourPadded0)},
    {relayout::kDepthToFourPadded1,sizeof(relayout::kDepthToFourPadded1)},
    {relayout::kDepthToFourPadded2,sizeof(relayout::kDepthToFourPadded2)},
    {relayout::kDepthToFourPadded3,sizeof(relayout::kDepthToFourPadded3)}};
  // Build every required PSO and binding before changing GPU attachments.
  std::array<IPipelineState*,4> pipelines{};
  std::array<RefCntAutoPtr<IShaderResourceBinding>,4> bindings{};
  const uint32_t count=to_four?4u:1u;
  for(uint32_t i=0;i<count;++i) {
    const uint32_t module=to_four?(padded?5u+i:i):4u;
    const RelayoutKey key{depth_transfer,b.Format,b.SampleCount,module};
    auto it=relayout_pipelines.find(key);
    if(it==relayout_pipelines.end()) {
      const auto& code=depth_transfer?depth_modules[module]:color_modules[module];
      auto ps=shader(code.first,code.second,SHADER_TYPE_PIXEL);
      if(!ps)return false;
      GraphicsPipelineStateCreateInfo ci{};
      ci.PSODesc.Name="EoR native sample relayout";
      ci.PSODesc.PipelineType=PIPELINE_TYPE_GRAPHICS;
      ci.PSODesc.ResourceLayout.DefaultVariableType=SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
      ci.pVS=relayout_vs;ci.pPS=ps;
      auto& g=ci.GraphicsPipeline;
      g.PrimitiveTopology=PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
      g.RasterizerDesc.CullMode=CULL_MODE_NONE;
      g.DepthStencilDesc.DepthEnable=depth_transfer;
      g.DepthStencilDesc.DepthWriteEnable=depth_transfer;
      g.DepthStencilDesc.DepthFunc=COMPARISON_FUNC_ALWAYS;
      g.DepthStencilDesc.StencilEnable=false;
      g.NumRenderTargets=depth_transfer?0u:1u;
      if(depth_transfer)g.DSVFormat=b.Format;else g.RTVFormats[0]=b.Format;
      g.SmplDesc.Count=static_cast<Uint8>(b.SampleCount);
      g.SampleMask=to_four?(1u<<i):0xffffffffu;
      RefCntAutoPtr<IPipelineState> pso;
      device->CreateGraphicsPipelineState(ci,&pso);
      if(!pso || pso->GetStatus(true)!=PIPELINE_STATE_STATUS_READY)return false;
      it=relayout_pipelines.emplace(key,RelayoutPipeline{std::move(pso)}).first;
    }
    pipelines[i]=it->second.pipeline.RawPtr();
    pipelines[i]->CreateShaderResourceBinding(&bindings[i],true);
    if(!bindings[i])return false;
    auto* variable=bindings[i]->GetVariableByName(SHADER_TYPE_PIXEL,"Source");
    if(!variable)return false;
    variable->Set(srv);
  }
  context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
  if(depth_transfer)context->SetRenderTargets(0,nullptr,target,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  else context->SetRenderTargets(1,&target,nullptr,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  const Viewport viewport{0.f,0.f,float(b.Width),float(b.Height),0.f,1.f};
  const Rect clip{0,0,int(b.Width),int(b.Height)};
  context->SetViewports(1,&viewport,b.Width,b.Height);
  context->SetScissorRects(1,&clip,b.Width,b.Height);
  for(uint32_t i=0;i<count;++i) {
    context->SetPipelineState(pipelines[i]);
    context->CommitShaderResources(bindings[i],RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->Draw(DrawAttribs{3,DRAW_FLAG_NONE});
  }
  context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
  return true;
}
// Stencil is an integer aspect, not a float depth channel. Vulkan core
// permits separate stencil-aspect SRVs; each bit is reconstructed with
// fixed stencil replace/write masks after a fragment discard test.
// No shader-stencil-export extension or sample-rate shading is required.
bool DiligentSceneTargets::State::RelayoutStencil(Diligent::ITexture* source,
    Diligent::ITexture* destination) {
  using namespace Diligent;
  if(!source || !destination || source==destination || !relayout_vs)return false;
  const auto& a=source->GetDesc();const auto& b=destination->GetDesc();
  const bool to_four=a.SampleCount==1u && b.SampleCount==4u &&
      MatchesNativeFourSampleGrid({a.Width,a.Height},{b.Width,b.Height});
  const bool to_single=a.SampleCount==4u && b.SampleCount==1u &&
      MatchesNativeFourSampleGrid({b.Width,b.Height},{a.Width,a.Height});
  const bool padded=to_four && NeedsNativeSampleEdgePadding({a.Width,a.Height});
  if((!to_four && !to_single) ||
     a.MipLevels!=1u || b.MipLevels!=1u || a.ArraySize!=1u || b.ArraySize!=1u ||
     !(a.BindFlags&BIND_SHADER_RESOURCE) || !(b.BindFlags&BIND_DEPTH_STENCIL) ||
     !SupportsPhysicalDepthStencilRelayout(a.Format,b.Format))return false;
  TextureViewDesc view{};
  view.ViewType=TEXTURE_VIEW_SHADER_RESOURCE;
  view.Format=GetPhysicalDepthStencilAspectViews(a.Format).stencil;
  RefCntAutoPtr<ITextureView> srv;
  source->CreateView(view,&srv);
  auto* target=destination->GetDefaultView(TEXTURE_VIEW_DEPTH_STENCIL);
  if(!srv || !target)return false;
  const std::pair<const uint32_t*,size_t> modules[]={
    {relayout::kStencilToFour0,sizeof(relayout::kStencilToFour0)},
    {relayout::kStencilToFour1,sizeof(relayout::kStencilToFour1)},
    {relayout::kStencilToFour2,sizeof(relayout::kStencilToFour2)},
    {relayout::kStencilToFour3,sizeof(relayout::kStencilToFour3)},
    {relayout::kStencilToSingle,sizeof(relayout::kStencilToSingle)},
    {relayout::kStencilToFourPadded0,sizeof(relayout::kStencilToFourPadded0)},
    {relayout::kStencilToFourPadded1,sizeof(relayout::kStencilToFourPadded1)},
    {relayout::kStencilToFourPadded2,sizeof(relayout::kStencilToFourPadded2)},
    {relayout::kStencilToFourPadded3,sizeof(relayout::kStencilToFourPadded3)}};
  const uint32_t count=to_four?4u:1u;
  std::array<IPipelineState*,32> pipelines{};
  std::array<RefCntAutoPtr<IShaderResourceBinding>,32> bindings{};
  // Prepare all immutable bit masks and PSOs before clearing destination.
  // Separate buffers prevent updates from racing in-flight GPU draws.
  for(uint32_t bit=0;bit<8u;++bit) {
    if(!stencil_masks[bit]) {
      const std::array<uint32_t,4> mask{1u<<bit,0,0,0};
      BufferDesc desc{};
      desc.Name="EoR immutable stencil bit";
      desc.Size=sizeof(mask);
      desc.Usage=USAGE_IMMUTABLE;
      desc.BindFlags=BIND_UNIFORM_BUFFER;
      BufferData data{};
      data.pData=mask.data();data.DataSize=sizeof(mask);
      device->CreateBuffer(desc,&data,&stencil_masks[bit]);
      if(!stencil_masks[bit])return false;
    }
  }
  for(uint32_t i=0;i<count;++i) {
    const uint32_t module=to_four?(padded?5u+i:i):4u;
    RefCntAutoPtr<IShader> ps;
    for(uint32_t bit=0;bit<8u;++bit) {
      const auto index=i*8u+bit;
      const StencilRelayoutKey key{b.Format,b.SampleCount,module,bit};
      auto it=stencil_relayout_pipelines.find(key);
      if(it==stencil_relayout_pipelines.end()) {
        if(!ps) {
          const auto& code=modules[module];
          ShaderCreateInfo ci{};
          ci.Desc.Name="EoR stencil aspect relayout";
          ci.Desc.ShaderType=SHADER_TYPE_PIXEL;
          ci.Desc.UseCombinedTextureSamplers=false;
          ci.EntryPoint="main";ci.ByteCode=code.first;ci.ByteCodeSize=code.second;
          device->CreateShader(ci,&ps);
          if(!ps || ps->GetStatus(true)!=SHADER_STATUS_READY)return false;
        }
        GraphicsPipelineStateCreateInfo ci{};
        ci.PSODesc.Name="EoR stencil bit relayout";
        ci.PSODesc.PipelineType=PIPELINE_TYPE_GRAPHICS;
        ci.PSODesc.ResourceLayout.DefaultVariableType=SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
        ci.pVS=relayout_vs;ci.pPS=ps;
        auto& g=ci.GraphicsPipeline;
        g.PrimitiveTopology=PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        g.RasterizerDesc.CullMode=CULL_MODE_NONE;
        g.NumRenderTargets=0;
        g.DSVFormat=b.Format;
        g.SmplDesc.Count=static_cast<Uint8>(b.SampleCount);
        g.SampleMask=to_four?(1u<<i):0xffffffffu;
        auto& ds=g.DepthStencilDesc;
        ds.DepthEnable=false;ds.DepthWriteEnable=false;
        ds.StencilEnable=true;ds.StencilReadMask=0xffu;
        ds.StencilWriteMask=static_cast<Uint8>(1u<<bit);
        ds.FrontFace.StencilFunc=COMPARISON_FUNC_ALWAYS;
        ds.FrontFace.StencilFailOp=STENCIL_OP_KEEP;
        ds.FrontFace.StencilDepthFailOp=STENCIL_OP_KEEP;
        ds.FrontFace.StencilPassOp=STENCIL_OP_REPLACE;
        ds.BackFace=ds.FrontFace;
        RefCntAutoPtr<IPipelineState> pso;
        device->CreateGraphicsPipelineState(ci,&pso);
        if(!pso || pso->GetStatus(true)!=PIPELINE_STATE_STATUS_READY)return false;
        it=stencil_relayout_pipelines.emplace(key,RelayoutPipeline{std::move(pso)}).first;
      }
      pipelines[index]=it->second.pipeline.RawPtr();
      pipelines[index]->CreateShaderResourceBinding(&bindings[index],true);
      if(!bindings[index])return false;
      auto* src=bindings[index]->GetVariableByName(SHADER_TYPE_PIXEL,"Source");
      auto* mask=bindings[index]->GetVariableByName(SHADER_TYPE_PIXEL,"StencilBit");
      if(!src || !mask)return false;
      src->Set(srv);mask->Set(stencil_masks[bit]);
    }
  }
  context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
  // Clear only stencil; preserve all depth values transferred earlier.
  context->ClearDepthStencil(target,CLEAR_STENCIL_FLAG,1.f,0,
      RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  // ClearDepthStencil may use a transfer operation. Force the tracked
  // attachment state before drawing so the clear precedes stencil RMW.
  const StateTransitionDesc barrier{destination,RESOURCE_STATE_UNKNOWN,
      RESOURCE_STATE_DEPTH_WRITE,STATE_TRANSITION_FLAG_UPDATE_STATE};
  context->TransitionResourceStates(1,&barrier);
  context->SetRenderTargets(0,nullptr,target,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  const Viewport viewport{0.f,0.f,float(b.Width),float(b.Height),0.f,1.f};
  const Rect clip{0,0,int(b.Width),int(b.Height)};
  context->SetViewports(1,&viewport,b.Width,b.Height);
  context->SetScissorRects(1,&clip,b.Width,b.Height);
  for(uint32_t i=0;i<count;++i)for(uint32_t bit=0;bit<8u;++bit) {
    const auto index=i*8u+bit;
    context->SetPipelineState(pipelines[index]);
    context->SetStencilRef(1u<<bit);
    context->CommitShaderResources(bindings[index],RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->Draw(DrawAttribs{3,DRAW_FLAG_NONE});
  }
  context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
  return true;
}
DiligentSceneTargets::DiligentSceneTargets(Diligent::IRenderDevice* d,Diligent::IDeviceContext* c)
    :state_(d && c ? std::make_unique<State>(d,c) : nullptr) {
  if (!state_) throw std::invalid_argument("Host EoR Vulkan device/context absent");
}
DiligentSceneTargets::~DiligentSceneTargets() noexcept {AbortScene();}
void DiligentSceneTargets::AbortScene() noexcept {
  if (!state_) return;
  if (state_->bound) {
    try {state_->context->SetRenderTargets(0,nullptr,nullptr,
               Diligent::RESOURCE_STATE_TRANSITION_MODE_NONE);} catch (...) {}
    state_->bound=false;
  }
  state_->mrt_bound=false;
  state_->physical_mrt_count=0;
  state_->ready=false;
  state_->prepared=false;
  state_->open_plan.reset();
  state_->completed_intermediates.clear();
  state_->intermediate_coverage.clear();
  state_->completed_color_relayouts.clear();state_->completed_depth_relayouts.clear();
}
void DiligentSceneTargets::Reset() noexcept {
  if(!state_)return;
  AbortScene();
  state_->clear_frames.clear();state_->clear_passes.clear();
  state_->resolved.Release();state_->depth.Release();state_->color.Release();
  state_->depth_resolve_views.clear();state_->blue_first_views.clear();state_->float24_decode_targets.clear();
  state_->colors.clear();state_->depths.clear();state_->intermediates.clear();
  state_->active_color=state_->active_depth=0;
  state_->physical={};state_->original={};state_->formats={};state_->samples=0;
}
bool DiligentSceneTargets::Prepare(const native::FrameGeometry& frame,
                                  VerifiedSceneFormat verified) {
  return PrepareImpl(frame,std::move(verified),{});
}
bool DiligentSceneTargets::PrepareOpen(const native::FrameGeometry& frame,
                                      OriginalOpenTargetPlan plan) {
  if(!plan.sequence || !plan.device || !plan.commands ||
     (!plan.front && !IsFrontAgnosticOpenPlan(plan)) ||
     !Same(frame.world,plan.physical) || !Same(frame.original_guest,plan.logical_screen) ||
     !native::HasFullNativeCompositePixels(frame.world,frame.composite,frame.backbuffer) ||
     !OriginalTargetGraphFitsBudget(plan.graph,frame,kMaxOriginalSceneImageBytes,true))
    return false;
  auto format=OriginalOpenSceneFormat(plan);
  // No terminal source identity, no resolved swapchain image.
  return PrepareImpl(frame,std::move(format),std::move(plan));
}
bool DiligentSceneTargets::PrepareImpl(const native::FrameGeometry& frame,
    VerifiedSceneFormat verified,std::optional<OriginalOpenTargetPlan> open) {
  const bool extending=state_->bound;
  if(extending) {
    if(!open || !state_->open_plan || state_->mrt_bound ||
       !state_->prepared || !Same(state_->physical,frame.world) ||
       !Same(state_->original,frame.original_guest) || state_->samples!=frame.samples ||
       !CanExtendOriginalOpenTargetStorage(*state_->open_plan,*open))return false;
    // A logical-only currently selected image must acquire storage at a
    // verified binding boundary, not silently change its physical bind.
    if((state_->active_color && !state_->color && open->graph.HasColor(state_->active_color)) ||
       (state_->active_depth && !state_->depth && open->graph.HasDepthImage(state_->active_depth)))
      return false;
  } else {
    state_->open_plan.reset();
  // Never allow BeginScene after Prepare fails or returns an old allocation.
  state_->prepared=false;
  state_->ready=false;
  state_->physical_mrt_count=0;
  state_->completed_intermediates.clear();
  state_->intermediate_coverage.clear();
  state_->completed_color_relayouts.clear();state_->completed_depth_relayouts.clear();
  }
  const auto& graph=verified.original_graph;
  if(graph.active() &&
     ((!graph.HasColor(graph.first_color) && !graph.HasUnusedColor(graph.first_color)) ||
      !graph.HasDepth(graph.first_depth) ||
      (!open && (!graph.HasColor(graph.final_color) ||
        graph.final_color!=verified.original_screen.guest_rt0 ||
        graph.front_buffer!=verified.original_screen.guest_front_buffer)) ||
      !OriginalTargetGraphFitsBudget(graph,frame,kMaxOriginalSceneImageBytes,bool(open))))
    return false;
  if(!frame.direct_engine_path_ready || !verified.original_color_format_verified ||
     !verified.original_depth_format_verified ||
     (Color(verified.color)==Diligent::TEX_FORMAT_UNKNOWN &&
      !(open && graph.colors.empty() && !graph.depths.empty() &&
        verified.color==NativeColorFormat::Unknown)) ||
     (verified.depth==NativeDepthFormat::None ?
          (!verified.original_screen.exact_guest_to_native_targets_verified || !verified.original_screen.guest_device ||
       (!open && !verified.original_screen.guest_rt0) || verified.original_screen.guest_depth) :
          Depth(verified.depth)==Diligent::TEX_FORMAT_UNKNOWN) ||
     !frame.world.width || !frame.world.height || frame.world.width>16384 ||
     frame.world.height>16384 || !frame.backbuffer.width || !frame.backbuffer.height ||
     frame.world.width>frame.backbuffer.width || frame.world.height>frame.backbuffer.height ||
     (frame.samples!=1 && frame.samples!=2 && frame.samples!=4 && frame.samples!=8) ||
     frame.composite.width!=frame.world.width ||
     frame.composite.height!=frame.world.height ||
     uint64_t(frame.composite.left)+frame.world.width>frame.backbuffer.width ||
     uint64_t(frame.composite.top)+frame.world.height>frame.backbuffer.height)
    return false;

  // Reject unsupported gamma working images before CreateTexture. A successful
  // VkImage allocation alone does not prove color-attachment blending, sampled
  // image use, transfer/resolve usage, or the actual requested MSAA count.
  const auto require_gamma_target=[&](uint32_t samples) {
    if(!state_->gamma_transfer_ready) {
      state_->gamma_transfer_ready=state_->gamma_transfer.Initialize(
          state_->device.RawPtr(),state_->context.RawPtr());
    }
    return state_->gamma_transfer_ready &&
        state_->gamma_transfer.SupportsXenosGammaTarget(samples);
  };
  bool gamma_target_present=false;
  if(graph.active()) {
    for(const uint32_t owner:graph.colors) {
      if(graph.ColorFormat(owner,NativeColorFormat::Unknown)!=
          NativeColorFormat::GammaRgba16Unorm)continue;
      gamma_target_present=true;
      if(!require_gamma_target(graph.Samples(owner,frame.samples)))return false;
    }
  } else if(verified.color==NativeColorFormat::GammaRgba16Unorm) {
    gamma_target_present=true;
    if(!require_gamma_target(frame.samples))return false;
  }
  // The single-sample resolved gamma image is sampled by the final PWL
  // present pass, even when the original color owner is multisampled.
  if(gamma_target_present && !require_gamma_target(1u))return false;
  // The final attachment contract applies equally to cached and newly
  // allocated targets. A changed final owner must not bypass validation
  // merely because the other image allocations are reusable.
  if(!open && graph.active() && (!Same(graph.HostExtent(graph.final_color,frame),frame.world) ||
       graph.Samples(graph.final_color,frame.samples)!=frame.samples ||
       graph.ColorFormat(graph.final_color,verified.color)!=verified.color))return false;
  if(!open && Same(state_->physical,frame.world) && Same(state_->original,frame.original_guest) && state_->samples==frame.samples &&
     state_->formats.color==verified.color && state_->formats.depth==verified.depth &&
     // A rejected original depth-only frame can leave the logical RT0
     // detached while the complete owned color/depth image store survives.
     // Reuse that store rather than allocating the whole scene again.
     (graph.active() ? !state_->colors.empty() : state_->color.RawPtr()!=nullptr) &&
     (state_->depth || verified.depth==NativeDepthFormat::None ||
                      graph.active()) && state_->resolved &&
     SameOriginalTargetStorage(state_->formats.original_graph,graph)) {
    // Native attachment storage is reusable at the same extent/format,
    // but the verified Xbox RT0/depth/front-buffer *owner* can change
    // after a menu transition, loading screen or resource recreation.
    // Never retain last Present's source identity with the new frame.
    if(graph.active()) {
      const auto final=state_->colors.find(graph.final_color);
      if(final==state_->colors.end() || !final->second)return false;
      if(frame.samples==1u) {
        // Present must sample the actual final color of this frame,
        // not the preceding frame's independent same-size texture.
        if(!final->second->GetDefaultView(Diligent::TEXTURE_VIEW_SHADER_RESOURCE))return false;
        state_->resolved=final->second;
      }
    }
    state_->formats=verified;
    if(graph.active()) {
      state_->active_color=graph.first_color;state_->active_depth=graph.first_depth;
      if(graph.HasColor(graph.first_color))state_->color=state_->colors.at(graph.first_color);
      else state_->color.Release();
      if(graph.HasDepthImage(graph.first_depth))state_->depth=state_->depths.at(graph.first_depth);
      else state_->depth.Release();
    }
    state_->prepared=true;
    return true;
  }
  // Transactional attachment allocation: a failure keeps the preceding
  // complete target set, rather than presenting an empty/half-size image.
  Diligent::RefCntAutoPtr<Diligent::ITexture> new_color,new_depth,new_resolved;
  decltype(state_->colors) new_colors,new_depths,new_intermediates;
  decltype(state_->depth_resolve_views) new_depth_resolve_views,new_blue_first_views;
  decltype(state_->float24_decode_targets) new_float24_decode_targets;
  Diligent::TextureDesc desc;
  desc.Name="EoR verified host color MSAA";
  desc.Type=Diligent::RESOURCE_DIM_TEX_2D;
  desc.Width=frame.world.width;desc.Height=frame.world.height;
  desc.MipLevels=1;desc.ArraySize=1;
  desc.SampleCount=frame.samples;
  desc.Format=Color(verified.color);
  desc.Usage=Diligent::USAGE_DEFAULT;
  desc.BindFlags=frame.samples==1 ?
     Diligent::BIND_FLAGS(Diligent::BIND_RENDER_TARGET|Diligent::BIND_SHADER_RESOURCE) :
     Diligent::BIND_RENDER_TARGET;
  auto set_extent=[&](uint32_t id) {
    const auto size=graph.HostExtent(id,frame);
    desc.Width=size.width;desc.Height=size.height;
  };
  const auto needs_gamma_resolve_srv=[&](uint32_t owner) {
    if(graph.ColorFormat(owner,NativeColorFormat::Unknown)!=
       NativeColorFormat::GammaRgba16Unorm)return false;
    for(const auto& [destination,sources]:graph.color_resolve_sources)
      if(destination!=graph.front_buffer && sources.contains(owner))return true;
    return false;
  };
  try {
    // Copy references only; existing VkImages and all initialized
    // contents remain owned. A failed new allocation cannot replace them.
    if(extending) {
      new_colors=state_->colors;new_depths=state_->depths;
      new_intermediates=state_->intermediates;
      new_depth_resolve_views=state_->depth_resolve_views;
      new_blue_first_views=state_->blue_first_views;
      new_float24_decode_targets=state_->float24_decode_targets;
    }
    // Some Vulkan implementations create handles for unsupported depth
    // formats. Validate the advertised attachment and sample count before
    // allocating any target, even if the first draw disables depth testing.
    if(verified.depth!=NativeDepthFormat::None) {
      const auto supported=[&](uint32_t owner,uint32_t samples) {
        const auto encoding=graph.DepthFormat(owner,verified.depth);
        return SelectPhysicalDepthAttachment(state_->device,Depth(encoding),samples)
            !=Diligent::TEX_FORMAT_UNKNOWN;
      };
      if(graph.active()) {
        if(graph.depths.empty())return false;
        for(auto id:graph.depths)
          if(!supported(id,graph.Samples(id,0)))return false;
      } else if(!supported(0u,frame.samples))return false;
    }
    if(!open) {
      if(graph.RelayoutParticipant(graph.final_color) ||
         needs_gamma_resolve_srv(graph.final_color))
        desc.BindFlags|=Diligent::BIND_SHADER_RESOURCE;
      state_->device->CreateTexture(desc,nullptr,&new_color);
      if(!new_color || !new_color->GetDefaultView(Diligent::TEXTURE_VIEW_RENDER_TARGET))return false;
    }
    if(graph.active()) {
      if(!open)new_colors.emplace(graph.final_color,new_color);
      for(uint32_t guest:graph.colors) {
        if(new_colors.contains(guest))continue;
        // Independently proven same backing: distinct logical owners,
        // one ordinary host texture with the original contents retained.
        if(!open && graph.ColorBacking(guest)==graph.ColorBacking(graph.final_color)) {
          if(!new_colors.emplace(guest,new_color).second)return false;
          continue;
        }
        Diligent::RefCntAutoPtr<Diligent::ITexture> color;
        desc.Name="EoR independent sequential host color";
        set_extent(guest);
        desc.Format=Color(graph.ColorFormat(guest,verified.color));
        desc.SampleCount=graph.Samples(guest,frame.samples);
        desc.BindFlags=desc.SampleCount==1 ?
            Diligent::BIND_FLAGS(Diligent::BIND_RENDER_TARGET|Diligent::BIND_SHADER_RESOURCE) :
            Diligent::BIND_RENDER_TARGET;
        if(graph.RelayoutParticipant(guest) || needs_gamma_resolve_srv(guest))
          desc.BindFlags|=Diligent::BIND_SHADER_RESOURCE;
        state_->device->CreateTexture(desc,nullptr,&color);
        if(!color || !color->GetDefaultView(Diligent::TEXTURE_VIEW_RENDER_TARGET))return false;
        if(!new_colors.emplace(guest,std::move(color)).second)return false;
      }
    }
    if(open) {
      for(auto id:graph.depths) {
        if(new_depths.contains(id))continue;
        desc.Name="EoR independent sequential host depth";
        set_extent(id);desc.SampleCount=graph.Samples(id,0);
        desc.Format=SelectPhysicalDepthAttachment(state_->device,
            Depth(graph.DepthFormat(id,verified.depth)),desc.SampleCount);
        if(desc.Format==Diligent::TEX_FORMAT_UNKNOWN)return false;
        desc.BindFlags=Diligent::BIND_DEPTH_STENCIL;
        Diligent::RefCntAutoPtr<Diligent::ITexture> depth;
        state_->device->CreateTexture(desc,nullptr,&depth);
        if(!depth || !depth->GetDefaultView(Diligent::TEXTURE_VIEW_DEPTH_STENCIL) ||
           !new_depths.emplace(id,std::move(depth)).second)return false;
      }
    } else if(verified.depth!=NativeDepthFormat::None) {
      desc.Name="EoR verified host depth";
      if(graph.active()) {
        if(graph.depths.empty())return false;
        set_extent(graph.depths.front());
        desc.SampleCount=graph.Samples(graph.depths.front(),frame.samples);
      }
      if(!graph.active())desc.SampleCount=frame.samples;
      desc.Format=SelectPhysicalDepthAttachment(state_->device,Depth(graph.DepthFormat(
          graph.active()?graph.depths.front():0u,verified.depth)),desc.SampleCount);
      if(desc.Format==Diligent::TEX_FORMAT_UNKNOWN)return false;
      desc.BindFlags=Diligent::BIND_DEPTH_STENCIL;
      if(graph.active() && graph.RelayoutParticipant(graph.depths.front()))desc.BindFlags|=Diligent::BIND_SHADER_RESOURCE;
      state_->device->CreateTexture(desc,nullptr,&new_depth);
      if(!new_depth || !new_depth->GetDefaultView(Diligent::TEXTURE_VIEW_DEPTH_STENCIL))return false;
      if(graph.active()) {
        if(graph.depths.empty())return false;
        new_depths.emplace(graph.depths.front(),new_depth);
        for(size_t i=1;i<graph.depths.size();++i) {
          Diligent::RefCntAutoPtr<Diligent::ITexture> depth;
          desc.Name="EoR independent sequential host depth";
          set_extent(graph.depths[i]);
          desc.SampleCount=graph.Samples(graph.depths[i],frame.samples);
          desc.Format=SelectPhysicalDepthAttachment(state_->device,Depth(graph.DepthFormat(graph.depths[i],verified.depth)),desc.SampleCount);
          if(desc.Format==Diligent::TEX_FORMAT_UNKNOWN)return false;
          desc.BindFlags=Diligent::BIND_DEPTH_STENCIL;
          if(graph.RelayoutParticipant(graph.depths[i]))desc.BindFlags|=Diligent::BIND_SHADER_RESOURCE;
          state_->device->CreateTexture(desc,nullptr,&depth);
          if(!depth || !depth->GetDefaultView(Diligent::TEXTURE_VIEW_DEPTH_STENCIL))return false;
          if(!new_depths.emplace(graph.depths[i],std::move(depth)).second)return false;
        }
      }
    }
    if(!open && frame.samples!=1) {
      desc.Name="EoR resolved host scene color";
      desc.Width=frame.world.width;desc.Height=frame.world.height;
      desc.SampleCount=1;desc.Format=Color(verified.color);
      desc.BindFlags=Diligent::BIND_FLAGS(Diligent::BIND_RENDER_TARGET|Diligent::BIND_SHADER_RESOURCE);
      state_->device->CreateTexture(desc,nullptr,&new_resolved);
      if(!new_resolved || !new_resolved->GetDefaultView(Diligent::TEXTURE_VIEW_SHADER_RESOURCE))return false;
    } else if(!open) {
      new_resolved=new_color;
      if(!new_resolved->GetDefaultView(Diligent::TEXTURE_VIEW_SHADER_RESOURCE))return false;
    }
    if(graph.active()) {
      desc.Name="EoR original intermediate Resolve image";
      desc.SampleCount=1;desc.Format=Color(verified.color);
      desc.BindFlags=Diligent::BIND_SHADER_RESOURCE;
      for(uint32_t guest:graph.resolves) {
        set_extent(guest);
        const bool depth=graph.HasDepthResolve(guest);
        desc.Format=depth?new_depths.at(graph.depth_resolves.at(guest))->GetDesc().Format:
            Color(graph.ColorFormat(guest,verified.color));
        if(depth)for(const auto& [dest,src]:graph.additional_depth_resolve_sources)
          if(dest==guest && new_depths.at(src)->GetDesc().Format!=desc.Format)return false;
        const auto resolve_sources=graph.color_resolve_sources.find(guest);
        const bool gamma_resolve=resolve_sources!=graph.color_resolve_sources.end() &&
            std::any_of(resolve_sources->second.begin(),resolve_sources->second.end(),
                [&](uint32_t source){return graph.ColorFormat(source,NativeColorFormat::Unknown)==
                    NativeColorFormat::GammaRgba16Unorm;});
        desc.BindFlags=depth?Diligent::BIND_FLAGS(Diligent::BIND_DEPTH_STENCIL|Diligent::BIND_SHADER_RESOURCE):
            gamma_resolve?Diligent::BIND_FLAGS(Diligent::BIND_RENDER_TARGET|Diligent::BIND_SHADER_RESOURCE):
                Diligent::BIND_SHADER_RESOURCE;
        if(const auto retained=new_intermediates.find(guest);retained!=new_intermediates.end()) {
          if(!retained->second || retained->second->GetDesc().Format!=desc.Format)return false;
          continue;
        }
        Diligent::RefCntAutoPtr<Diligent::ITexture> target;
        state_->device->CreateTexture(desc,nullptr,&target);
        if(!target)return false;
        if(depth) {
          const bool float24=graph.HasFloat24DepthResolve(guest);
          Diligent::RefCntAutoPtr<Diligent::ITexture> decoded;
          if(float24) {
            if(desc.Format!=Diligent::TEX_FORMAT_D32_FLOAT_S8X24_UINT || !state_->PrepareFloat24ResolvePipeline())return false;
            auto output=desc;output.Name="EoR original-range float24 depth Resolve";
            output.Format=Diligent::TEX_FORMAT_R32_FLOAT;
            output.BindFlags=Diligent::BIND_FLAGS(Diligent::BIND_RENDER_TARGET|Diligent::BIND_SHADER_RESOURCE);
            state_->device->CreateTexture(output,nullptr,&decoded);
            if(!decoded || !decoded->GetDefaultView(Diligent::TEXTURE_VIEW_RENDER_TARGET))return false;
            if(!new_float24_decode_targets.emplace(guest,decoded).second)return false;
          }
          Diligent::TextureViewDesc view{};
          view.ViewType=Diligent::TEXTURE_VIEW_SHADER_RESOURCE;
          if(float24)view.Format=Diligent::TEX_FORMAT_R32_FLOAT;
          else if(desc.Format==Diligent::TEX_FORMAT_D24_UNORM_S8_UINT)
            view.Format=Diligent::TEX_FORMAT_R24_UNORM_X8_TYPELESS;
          else if(desc.Format==Diligent::TEX_FORMAT_D32_FLOAT_S8X24_UINT)
            view.Format=Diligent::TEX_FORMAT_R32_FLOAT_X8X24_TYPELESS;
          else return false;
          view.Swizzle={Diligent::TEXTURE_COMPONENT_SWIZZLE_R,Diligent::TEXTURE_COMPONENT_SWIZZLE_R,
                        Diligent::TEXTURE_COMPONENT_SWIZZLE_ONE,Diligent::TEXTURE_COMPONENT_SWIZZLE_ONE};
          Diligent::RefCntAutoPtr<Diligent::ITextureView> srv;
          (float24?decoded.RawPtr():target.RawPtr())->CreateView(view,&srv);
          if(!srv || !new_depth_resolve_views.emplace(guest,std::move(srv)).second)return false;
        } else {
          if(!target->GetDefaultView(Diligent::TEXTURE_VIEW_SHADER_RESOURCE))return false;
          if(desc.Format==Diligent::TEX_FORMAT_RGBA8_UNORM) {
            Diligent::TextureViewDesc view{};
            view.ViewType=Diligent::TEXTURE_VIEW_SHADER_RESOURCE;
            view.Format=desc.Format;
            view.Swizzle={Diligent::TEXTURE_COMPONENT_SWIZZLE_B,Diligent::TEXTURE_COMPONENT_SWIZZLE_G,
                          Diligent::TEXTURE_COMPONENT_SWIZZLE_R,Diligent::TEXTURE_COMPONENT_SWIZZLE_A};
            Diligent::RefCntAutoPtr<Diligent::ITextureView> srv;
            target->CreateView(view,&srv);
            if(!srv || !new_blue_first_views.emplace(guest,std::move(srv)).second)return false;
          }
        }
        if(!new_intermediates.emplace(guest,std::move(target)).second)return false;
      }
    }
  } catch (...) {return false;}
  if(!extending) {
    state_->clear_frames.clear();
    state_->color=std::move(new_color);
    state_->depth=std::move(new_depth);
    state_->resolved=std::move(new_resolved);
  }
  state_->colors=std::move(new_colors);
  state_->depths=std::move(new_depths);
  state_->depth_resolve_views=std::move(new_depth_resolve_views);
  state_->float24_decode_targets=std::move(new_float24_decode_targets);
  state_->blue_first_views=std::move(new_blue_first_views);
  state_->intermediates=std::move(new_intermediates);
  if(!extending)state_->active_color=state_->active_depth=0;
  if(!extending && graph.active()) {
    state_->active_color=graph.first_color;state_->active_depth=graph.first_depth;
    if(graph.HasColor(graph.first_color))state_->color=state_->colors.at(graph.first_color);
      else state_->color.Release();
    if(graph.HasDepthImage(graph.first_depth))state_->depth=state_->depths.at(graph.first_depth);
    else state_->depth.Release();
  }
  state_->physical=frame.world;state_->original=frame.original_guest;
  state_->formats=std::move(verified);
  state_->open_plan=std::move(open);
  state_->samples=frame.samples;
  state_->prepared=true;
  return true;
}
bool DiligentSceneTargets::SealOpen(const native::FrameGeometry& frame,
    const xdk::Frame& source,const OriginalFullColorOverwrites* overwrites) {
  if(!state_ || !state_->open_plan || !state_->bound || !state_->prepared ||
     state_->mrt_bound || !Same(frame.world,state_->physical) ||
     !Same(frame.original_guest,state_->original) ||
     !frame.direct_engine_path_ready ||
     !native::HasFullNativeCompositePixels(frame.world,frame.composite,frame.backbuffer))
    return false;
  const auto& open=*state_->open_plan;
  if(source.sequence!=open.sequence || source.commands.size()<=open.commands ||
     source.calls.size()<open.draws)return false;
  try {
    auto complete=PlanOriginalNativeTargets(source,open.logical_screen.width,
        open.logical_screen.height,nullptr,overwrites,nullptr,frame.world);
    if(!complete || complete->samples!=frame.samples)return false;
    auto& format=complete->format;
    const auto& screen=format.original_screen;
    const auto& graph=format.original_graph;
    if(!screen.exact_guest_to_native_targets_verified ||
       !screen.final_resolve_to_front_buffer_verified ||
       screen.guest_device!=open.device ||
       (open.front && screen.guest_front_buffer!=open.front) ||
       graph.front_buffer!=screen.guest_front_buffer || screen.guest_rt0!=graph.final_color ||
       !OriginalTargetGraphFitsBudget(graph,frame) ||
       !Same(graph.HostExtent(graph.final_color,frame),frame.world) ||
       graph.Samples(graph.final_color,0)!=frame.samples ||
       graph.ColorFormat(graph.final_color,NativeColorFormat::Unknown)!=format.color)
      return false;
    // Sealing cannot reinterpret a previously recorded image, invent a
    // late alias, or replace a clear/Resolve destination. If the suffix
    // introduces additional storage it must first extend the open graph.
    if(!CanSealOriginalOpenTargetStorage(open,graph))return false;
    const auto final=state_->colors.find(graph.final_color);
    if(final==state_->colors.end() || !final->second ||
       final->second->GetDesc().SampleCount!=frame.samples)return false;
    Diligent::RefCntAutoPtr<Diligent::ITexture> resolved;
    if(frame.samples==1u)resolved=final->second;
    else {
      auto desc=final->second->GetDesc();
      desc.Name="EoR sealed native scene color";
      desc.SampleCount=1;
      desc.BindFlags=Diligent::BIND_FLAGS(Diligent::BIND_RENDER_TARGET|Diligent::BIND_SHADER_RESOURCE);
      state_->device->CreateTexture(desc,nullptr,&resolved);
    }
    if(!resolved || !resolved->GetDefaultView(Diligent::TEXTURE_VIEW_SHADER_RESOURCE))return false;
    state_->formats=std::move(format);
    state_->resolved=std::move(resolved);
    // The first prefix cannot know final screen MSAA. All retained images
    // already passed exact sample-count/storage checks above. Adopt the
    // real final sample count only when that actual owner is sealed.
    state_->samples=frame.samples;
    state_->open_plan.reset();
    // No attachment rebind, scene restart or Resolve here. The original
    // remaining commands must execute in order before ResolveScene().
    return true;
  } catch(...) {return false;}
}
bool DiligentSceneTargets::BeginScene() {
  if (!state_ || !state_->prepared || state_->bound ||
      (!state_->resolved && !state_->open_plan) ||
      (!state_->color && !state_->formats.original_graph.active())) return false;
  state_->ready=false;
  try {
    auto* rtv=state_->color ? state_->color->GetDefaultView(Diligent::TEXTURE_VIEW_RENDER_TARGET) : nullptr;
    state_->depth_bound=state_->formats.original_graph.active() ?
        state_->formats.original_graph.HasDepthImage(state_->active_depth) :
        state_->formats.depth!=NativeDepthFormat::None;
    auto* dsv=state_->depth ? state_->depth->GetDefaultView(Diligent::TEXTURE_VIEW_DEPTH_STENCIL) : nullptr;
    if((state_->color && !rtv) || (state_->depth_bound && !dsv))return false;
    // A driver may bind the target and then throw (device loss/resize).
    // Record ownership first so AbortScene always attempts to detach it.
    state_->bound=true;
    if(state_->formats.original_graph.active()) {
      // The first proven source pass may clear only color while retaining
      // a differently sized depth surface for the following pass. Use the
      // same deferred attachment binding as later XDK target changes.
      if(!BindOriginalAttachments()) {AbortScene();return false;}
    } else {
      state_->context->SetRenderTargets(1,&rtv,dsv,Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    }
    // Diligent's viewport constructor takes (left,top,width,height).
    // Passing just physical width/height must never be interpreted as a
    // top-left coordinate and lose the real screen-sized Vulkan viewport.
    const auto extent=ActiveHostExtent();
    // A logical RT selection may precede the first real attachment.
    // The draw binds its own viewport before it emits geometry.
    if(!extent.width || !extent.height)return true;
    const Diligent::Viewport viewport{
        0.f,0.f,
        static_cast<float>(extent.width),
        static_cast<float>(extent.height),
        0.f,1.f};
    state_->context->SetViewports(1,&viewport,extent.width,extent.height);
    const Diligent::Rect clip{0,0,int(extent.width),int(extent.height)};
    state_->context->SetScissorRects(1,&clip,extent.width,extent.height);
    return true;
  } catch (...) {AbortScene();return false;}
}
bool DiligentSceneTargets::DepthBound() const noexcept {
  if(!state_ || !state_->bound || !state_->depth_bound)return false;
  if(!state_->formats.original_graph.active())return true;
  if(!state_->color)return !state_->active_color && state_->depth;
  if(!state_->depth ||
     !state_->formats.original_graph.HasCompatibleDepthImage(
        state_->active_color,state_->active_depth))return false;
  const auto& a=state_->color->GetDesc();
  const auto& b=state_->depth->GetDesc();
  return a.Width && a.Height && a.Width==b.Width && a.Height==b.Height &&
      a.SampleCount==b.SampleCount;
}
bool DiligentSceneTargets::SetDepthBound(bool bind) {
  if(!state_ || !state_->bound || state_->mrt_bound || !state_->color || (bind && !state_->depth))return false;
  if(bind && state_->formats.original_graph.active()) {
    const auto& a=state_->color->GetDesc();
    const auto& b=state_->depth->GetDesc();
    if(!state_->formats.original_graph.HasCompatibleDepthImage(
         state_->active_color,state_->active_depth) ||
       !a.Width || !a.Height || a.Width!=b.Width || a.Height!=b.Height ||
       a.SampleCount!=b.SampleCount)return false;
  }
  if(state_->depth_bound==bind)return EnsureOriginalSingleDrawTarget();
  auto* rtv=state_->color->GetDefaultView(Diligent::TEXTURE_VIEW_RENDER_TARGET);
  auto* dsv=bind ? state_->depth->GetDefaultView(Diligent::TEXTURE_VIEW_DEPTH_STENCIL) : nullptr;
  if(!rtv || (bind && !dsv))return false;
  try {
    state_->context->SetRenderTargets(1,&rtv,dsv,Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    state_->depth_bound=bind;
    state_->physical_mrt_count=0;
    return true;
  } catch (...) {AbortScene();return false;}
}
uint32_t DiligentSceneTargets::ActiveOriginalColor() const noexcept {return state_?state_->active_color:0u;}
uint32_t DiligentSceneTargets::ActiveOriginalDepth() const noexcept {return state_?state_->active_depth:0u;}
native::Size DiligentSceneTargets::ActiveHostExtent() const noexcept {
  if(!state_)return {};
  const auto* texture=state_->color ? state_->color.RawPtr() :
      (DepthBound() ? state_->depth.RawPtr() : nullptr);
  if(!texture)return {};
  const auto& desc=texture->GetDesc();
  return {desc.Width,desc.Height};
}
native::Size DiligentSceneTargets::ActiveSourceExtent(native::Size fallback) const noexcept {
  return state_ ? state_->formats.original_graph.SourceExtent(
      state_->color?state_->active_color:state_->active_depth,fallback) : fallback;
}
bool DiligentSceneTargets::BindOriginalAttachments() {
  using namespace Diligent;
  state_->physical_mrt_count=0;
  if(state_->depth_bound && !state_->depth)return false;
  auto* rtv=state_->color ? state_->color->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET) : nullptr;
  auto* dsv=state_->depth_bound ? state_->depth->GetDefaultView(TEXTURE_VIEW_DEPTH_STENCIL) : nullptr;
  if((state_->color && !rtv) || (state_->depth_bound && !dsv))return false;
  try {
    if(!rtv) {
      if(!state_->formats.original_graph.HasUnusedColor(state_->active_color))return false;
      // Only a null RT0 can own a depth-only ClearF. A nonzero
      // logical-only RT0 retains the selection without binding an image.
      state_->context->SetRenderTargets(0,nullptr,state_->active_color ? nullptr : dsv,
          RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      return true;
    }
    // XDK changes RT and depth independently. Preserve the logical
    // depth selection but bind only color for an incompatible pair.
    // Source preflight still rejects any operation consuming that depth.
    if(state_->depth_bound) {
      const auto& a=state_->color->GetDesc();
      const auto& b=state_->depth->GetDesc();
      if(!state_->formats.original_graph.HasCompatibleDepthImage(
             state_->active_color,state_->active_depth) ||
         !a.Width || !a.Height || a.Width!=b.Width || a.Height!=b.Height ||
         a.SampleCount!=b.SampleCount) {
        state_->context->SetRenderTargets(1,&rtv,nullptr,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        return true;
      }
    }
    state_->context->SetRenderTargets(1,&rtv,dsv,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    return true;
  } catch (...) {AbortScene();return false;}
}
bool DiligentSceneTargets::BindOriginalDrawColorTargets(
    const xdk::OriginalVsMatrices& live,const Diligent::GraphicsPipelineDesc& pipeline) {
  using namespace Diligent;
  if(!state_ || !state_->prepared || !state_->bound || state_->mrt_bound || !state_->color ||
     !state_->formats.original_screen.exact_guest_to_native_targets_verified ||
     live.original_guest_device!=state_->formats.original_screen.guest_device ||
     live.original_rt0_guest_object!=state_->active_color ||
     live.original_depth_guest_object!=state_->active_depth)return false;
  const auto plan=PlanOriginalNativeMrtAttachments(state_->formats.original_graph,live,pipeline.NumRenderTargets);
  if(!plan || plan->samples!=pipeline.SmplDesc.Count)return false;
  std::array<ITextureView*,4> views{};
  std::array<ITexture*,4> images{};
  const auto& main=state_->color->GetDesc();
  for(uint32_t slot=0;slot<plan->count;++slot) {
    const auto found=state_->colors.find(plan->owners[slot]);
    if(found==state_->colors.end() || !found->second)return false;
    auto* image=found->second.RawPtr();
    const auto& desc=image->GetDesc();
    if(desc.Width!=main.Width || desc.Height!=main.Height ||
       desc.SampleCount!=plan->samples || desc.Format!=Color(plan->formats[slot]) ||
       desc.Format!=pipeline.RTVFormats[slot])return false;
    if(slot==0 && image!=state_->color.RawPtr())return false;
    for(uint32_t previous=0;previous<slot;++previous)if(images[previous]==image)return false;
    images[slot]=image;
    views[slot]=image->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
    if(!views[slot])return false;
  }
  const bool depth_bound=DepthBound();
  auto* depth=depth_bound && state_->depth ?
      state_->depth->GetDefaultView(TEXTURE_VIEW_DEPTH_STENCIL) : nullptr;
  if((depth_bound && !depth) ||
     pipeline.DSVFormat!=(depth?depth->GetDesc().Format:TEX_FORMAT_UNKNOWN))return false;
  if(depth) {
    const auto& desc=state_->depth->GetDesc();
    if(desc.Width!=main.Width || desc.Height!=main.Height || desc.SampleCount!=plan->samples)
      return false;
  }
  try {
    // Diligent emits one actual Vulkan attachment set, in original slot
    // order. No duplicate surface, guessed format or one-RT fallback.
    state_->mrt_bound=true;
    // Like the deferred attachment binding in other native ports, keep
    // the actual physical set across consecutive compatible draws. The
    // source owners, formats, samples and depth were validated above.
    if(state_->physical_mrt_count!=plan->count ||
       state_->physical_mrt_owners!=plan->owners) {
      state_->context->SetRenderTargets(plan->count,views.data(),depth,
          RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      state_->physical_mrt_count=plan->count;
      state_->physical_mrt_owners=plan->owners;
    }
    return true;
  } catch (...) {AbortScene();return false;}
}
bool DiligentSceneTargets::BindOriginalDepthOnlyDrawTarget(
    const xdk::OriginalVsMatrices& live,const Diligent::GraphicsPipelineDesc& pipeline) {
  using namespace Diligent;
  if(!state_ || !state_->prepared || !state_->bound || state_->mrt_bound ||
     !state_->formats.original_screen.exact_guest_to_native_targets_verified ||
     !state_->formats.original_graph.active() ||
     !xdk::HasOriginalDepthOnlyFramebuffer(live) ||
     live.original_guest_device!=state_->formats.original_screen.guest_device ||
     state_->active_color || state_->color ||
     live.original_depth_guest_object!=state_->active_depth ||
     !DepthBound() || !state_->depth ||
     pipeline.NumRenderTargets || pipeline.DSVFormat==TEX_FORMAT_UNKNOWN ||
     (!pipeline.DepthStencilDesc.DepthEnable && !pipeline.DepthStencilDesc.StencilEnable))
    return false;
  for(const auto format:pipeline.RTVFormats)
    if(format!=TEX_FORMAT_UNKNOWN)return false;
  const auto& graph=state_->formats.original_graph;
  if(!OriginalDrawDepthAttachment(graph,live))return false;
  const auto* dsv=state_->depth->GetDefaultView(TEXTURE_VIEW_DEPTH_STENCIL);
  const auto& desc=state_->depth->GetDesc();
  if(!dsv || dsv->GetDesc().Format!=pipeline.DSVFormat ||
     desc.SampleCount!=pipeline.SmplDesc.Count ||
     desc.SampleCount!=graph.Samples(state_->active_depth,0) ||
     !desc.Width || !desc.Height)return false;
  // The timeline binds the DSV on SetRenderTarget/SetDepthStencilSurface.
  // Reuse it unless a deferred MRT scope needs restoration.
  return EnsureOriginalSingleDrawTarget();
}
bool DiligentSceneTargets::RestoreOriginalDrawColorTargets() {
  if(!state_ || !state_->bound || !state_->mrt_bound)return false;
  // End logical scope only. Rebind RT0 lazily at the next single-target
  // draw/clear, actual attachment change, or detach for Resolve.
  state_->mrt_bound=false;
  return true;
}
bool DiligentSceneTargets::EnsureOriginalSingleDrawTarget() {
  if(!state_ || !state_->bound || state_->mrt_bound)return false;
  if(!state_->physical_mrt_count)return true;
  if(!BindOriginalAttachments()) {AbortScene();return false;}
  return true;
}
bool DiligentSceneTargets::SuspendForRecordedSegment() {
  if(!state_ || !state_->prepared || !state_->bound || state_->mrt_bound ||
     !state_->formats.original_graph.active())return false;
  try {
    // Actual attachment contents survive the implicit render-scope end.
    // Physical MRT caching must not survive the command-buffer reset.
    state_->context->SetRenderTargets(0,nullptr,nullptr,Diligent::RESOURCE_STATE_TRANSITION_MODE_NONE);
    state_->physical_mrt_count=0;
    return true;
  } catch(...) {AbortScene();return false;}
}
bool DiligentSceneTargets::ResumeAfterRecordedSegment() {
  if(!state_ || !state_->prepared || !state_->bound || state_->mrt_bound ||
     !state_->formats.original_graph.active())return false;
  // Rebind the exact logical RT0/DSV pair. The next Draw restores MRT,
  // viewport, scissor, PSO, constants and descriptor state as usual.
  return BindOriginalAttachments();
}
bool DiligentSceneTargets::SetOriginalColorTarget(uint32_t guest) {
  if(!state_ || !state_->bound || state_->mrt_bound || !state_->formats.original_graph.active())return false;
  if(state_->formats.original_graph.HasUnusedColor(guest)) {
    if(guest==state_->active_color && !state_->color)return true;
    try {
      // Preserve the original logical RT0, but do not bind the previous
      // color image or allocate a guessed surface for a transient bind.
      state_->color.Release();state_->active_color=guest;
      if(!BindOriginalAttachments()){AbortScene();return false;}
      return true;
    } catch(...) {AbortScene();return false;}
  }
  const auto it=state_->colors.find(guest);
  if(it==state_->colors.end())return false;
  if(guest==state_->active_color)return true;
  const auto& transfers=state_->formats.original_graph.color_sample_relayouts;
  if(const auto transfer=transfers.find(guest);
      transfer!=transfers.end() && !state_->completed_color_relayouts.contains(guest)) {
    const auto source=state_->colors.find(transfer->second);
    try {
      if(source==state_->colors.end() || !source->second || !it->second ||
         source->second.RawPtr()==it->second.RawPtr()) {
        AbortScene();return false;
      }
      const auto& uniform=state_->formats.original_graph.uniform_color_relayouts;
      if(const auto proof=uniform.find(guest);proof!=uniform.end()) {
        // A complete uniform UNORM image has the same value in every
        // sample. Populate the new VkImage by a native clear instead of
        // binding the old image and executing 1/4 sample-permutation draws.
        // All logical/physical extent and sample checks were performed by
        // Prepare's target budget; retain the format and view checks here.
        using namespace Diligent;
        auto* target=it->second->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
        if(!target || source->second->GetDesc().Format!=TEX_FORMAT_RGBA8_UNORM ||
           it->second->GetDesc().Format!=TEX_FORMAT_RGBA8_UNORM ||
           !IsNativeUniformClearColor(proof->second)) {
          AbortScene();return false;
        }
        state_->context->SetRenderTargets(1,&target,nullptr,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        state_->context->ClearRenderTarget(target,proof->second.data(),RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        state_->physical_mrt_count=0;
      } else if(!state_->Relayout(source->second,it->second,false)) {
        AbortScene();return false;
      }
      state_->completed_color_relayouts.insert(guest);
    } catch(...) {AbortScene();return false;}
  }
  state_->color=it->second;state_->active_color=guest;
  if(!BindOriginalAttachments()) {
    // This source RT switch already changed our active guest owner.
    // Do not let a failed Vulkan attachment change contaminate the next Draw.
    AbortScene();
    return false;
  }
  return true;
}
bool DiligentSceneTargets::SetOriginalDepthTarget(uint32_t guest) {
  if(!state_ || !state_->bound || state_->mrt_bound || !state_->formats.original_graph.active())return false;
  if(guest==state_->active_depth)return true;
  const auto& graph=state_->formats.original_graph;
  if(!graph.HasDepth(guest))return false;
  const auto it=state_->depths.find(guest);
  const bool physical=graph.HasDepthImage(guest);
  if(physical && it==state_->depths.end())return false;
  if(const auto transfer=graph.depth_sample_relayouts.find(guest);
      transfer!=graph.depth_sample_relayouts.end() && !state_->completed_depth_relayouts.contains(guest)) {
    const auto source=state_->depths.find(transfer->second);
    try {
      if(!physical || source==state_->depths.end() ||
         graph.float24_depth_owners.contains(guest)!=graph.float24_depth_owners.contains(transfer->second) ||
         !state_->Relayout(source->second,it->second,true) ||
         (graph.stencil_sample_relayouts.contains(guest) &&
          !state_->RelayoutStencil(source->second,it->second))) {
        AbortScene();return false;
      }
      state_->completed_depth_relayouts.insert(guest);
    } catch(...) {AbortScene();return false;}
  }
  if(physical)state_->depth=it->second;else state_->depth.Release();
  state_->active_depth=guest;state_->depth_bound=physical;
  // A physical DSV may be cleared with RT0 detached; bind it alone.
  if(!BindOriginalAttachments()) {
    AbortScene();
    return false;
  }
  return true;
}
bool DiligentSceneTargets::ResolveOriginalIntermediate(uint32_t guest,
    const std::optional<xdk::OriginalResolveRegion>& source_region) {
  using namespace Diligent;
  if(!state_ || !state_->bound || state_->mrt_bound || !state_->color ||
     !state_->formats.original_graph.active() ||
     !state_->formats.original_graph.HasColorResolveSource(guest,state_->active_color))return false;
  const auto it=state_->intermediates.find(guest);
  if(it==state_->intermediates.end() || !it->second)return false;
  const auto& src=state_->color->GetDesc();const auto& dst=it->second->GetDesc();
  const bool gamma_resolve=state_->formats.original_graph.ColorFormat(
      state_->active_color,state_->formats.color)==NativeColorFormat::GammaRgba16Unorm;
  if((src.Format!=dst.Format && !gamma_resolve) || dst.SampleCount!=1 ||
     (!source_region && (src.Width!=dst.Width || src.Height!=dst.Height)))return false;
  if(gamma_resolve && (src.Format!=TEX_FORMAT_RGBA16_UNORM ||
      dst.Format!=TEX_FORMAT_RGBA8_UNORM || !(dst.BindFlags&BIND_RENDER_TARGET) ||
      (!source_region && (src.Width!=dst.Width || src.Height!=dst.Height))))return false;
  // Color-only resolve is legal with a temporarily incompatible depth
  // binding. It runs detached; rebind through the same deferred-pair
  // mechanism as SetOriginalColorTarget/SetOriginalDepthTarget.
  std::optional<xdk::OriginalResolveRegion> mapped;
  if(source_region) {
    const auto source=ActiveSourceExtent(state_->original);
    const auto destination=state_->formats.original_graph.SourceExtent(guest,state_->original);
    mapped=xdk::MapOriginalResolveRegion(*source_region,source.width,source.height,
        destination.width,destination.height,src.Width,src.Height,dst.Width,dst.Height);
    if(!mapped)return false;
    // A partial copy can initialize untouched destination texels.
    // Do not expose the SRV until the union covers all original texels.
  }
  const auto physical=mapped?MakeNativeTransferRegion(mapped->source,mapped->destination):std::nullopt;
  if(mapped && !physical)return false;
  const auto transfer=PlanNativeImageTransfer(TransferImage(src),TransferImage(dst),
      physical,false);
  if((!gamma_resolve && !transfer) || state_->color.RawPtr()==it->second.RawPtr())return false;
  try {
    // Each original Resolve captures the active host color contents at
    // this exact chronology point. A separate texture remains readable
    // while the source RT is rebound for subsequent original draws.
    state_->context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
    bool copied=false;
    if(gamma_resolve) {
      if(!state_->gamma_transfer_ready) {
        state_->gamma_transfer_ready=state_->gamma_transfer.Initialize(
            state_->device.RawPtr(),state_->context.RawPtr());
        if(!state_->gamma_transfer_ready){AbortScene();return false;}
      }
      auto* source_view=state_->color->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
      auto* destination_view=it->second->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
      const NativeTransferRegion conversion_region=physical.value_or(
          NativeTransferRegion{{0u,0u,src.Width,src.Height},{0u,0u}});
      copied=source_view && destination_view &&
          state_->gamma_transfer.CopyXenosGammaRegion(
              source_view,destination_view,conversion_region);
    } else {
      copied=SubmitNativeImageTransfer(state_->device.RawPtr(),state_->context.RawPtr(),
          state_->color.RawPtr(),it->second.RawPtr(),*transfer);
    }
    if(!copied) {AbortScene();return false;}
    if(!BindOriginalAttachments()) {AbortScene();return false;}
    const auto source=ActiveSourceExtent(state_->original);
    const auto destination=state_->formats.original_graph.SourceExtent(guest,state_->original);
    if(!source_region || (source.width==destination.width && source.height==destination.height &&
         source_region->IsFull(destination.width,destination.height)) ||
       (!state_->completed_intermediates.contains(guest) &&
        RecordOriginalResolveCoverage(state_->intermediate_coverage[guest],
            *source_region,source.width,source.height,destination.width,destination.height))) {
      state_->completed_intermediates.insert(guest);
      state_->intermediate_coverage.erase(guest);
    }
    return true;
  } catch (...) {AbortScene();return false;}
}
bool DiligentSceneTargets::ResolveOriginalDepthIntermediate(uint32_t guest,uint32_t source,
    const std::optional<xdk::OriginalResolveRegion>& source_region) {
  using namespace Diligent;
  if(!state_ || !state_->bound || state_->active_depth!=source || !state_->depth ||
     !EnsureOriginalSingleDrawTarget())return false;
  const auto& graph=state_->formats.original_graph;
  if(!graph.HasDepthResolveSource(guest,source) ||
     !state_->depth_resolve_views.contains(guest))return false;
  const auto it=state_->intermediates.find(guest);
  if(it==state_->intermediates.end() || !it->second ||
     it->second.RawPtr()==state_->depth.RawPtr())return false;
  const auto& src=state_->depth->GetDesc();const auto& dst=it->second->GetDesc();
  if(src.SampleCount!=1 || dst.SampleCount!=1 || src.Format!=dst.Format)return false;
  const auto original_src=graph.SourceExtent(source,state_->original);
  const auto original_dst=graph.SourceExtent(guest,state_->original);
  const auto region=source_region.value_or(xdk::OriginalResolveRegion{
      {0,0,int32_t(original_src.width),int32_t(original_src.height)},{0,0}});
  if(!source_region && (original_src.width!=original_dst.width ||
     original_src.height!=original_dst.height))return false;
  const auto mapped=xdk::MapOriginalResolveRegion(region,
      original_src.width,original_src.height,original_dst.width,original_dst.height,
      src.Width,src.Height,dst.Width,dst.Height);
  if(!mapped)return false;
  const auto physical=MakeNativeTransferRegion(mapped->source,mapped->destination);
  if(!physical)return false;
  const auto transfer=PlanNativeImageTransfer(TransferImage(src),TransferImage(dst),physical,true);
  if(!transfer)return false;
  try {
    state_->context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
    const bool padded_atlas=graph.three_cascade_atlas_padding.contains(guest);
    if(padded_atlas && !state_->completed_intermediates.contains(guest) &&
       !state_->intermediate_coverage.contains(guest)) {
      auto* dsv=it->second->GetDefaultView(TEXTURE_VIEW_DEPTH_STENCIL);
      if(!dsv){AbortScene();return false;}
      // Initialize only the native destination, BEFORE its first original
      // copy. All three real tiles overwrite this clear; no original
      // shadow depth is replaced. Force a state transition between clear
      // and copy so their overlapping transfer writes are synchronized.
      state_->context->ClearDepthStencil(dsv,CLEAR_DEPTH_FLAG,1.0f,0,
          RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      const StateTransitionDesc barrier{it->second.RawPtr(),RESOURCE_STATE_UNKNOWN,
          RESOURCE_STATE_DEPTH_WRITE,STATE_TRANSITION_FLAG_UPDATE_STATE};
      state_->context->TransitionResourceStates(1,&barrier);
    }
    if(!SubmitNativeImageTransfer(state_->device.RawPtr(),state_->context.RawPtr(),state_->depth.RawPtr(),
        it->second.RawPtr(),*transfer)) {AbortScene();return false;}
    if(!state_->completed_intermediates.contains(guest)) {
      auto& coverage=state_->intermediate_coverage[guest];
      const bool full=RecordOriginalResolveCoverage(coverage,region,
          original_src.width,original_src.height,original_dst.width,original_dst.height);
      // Do not expose the padded atlas until all three actual source
      // regions have been copied, even though its padding is defined.
      if(full || (padded_atlas &&
          coverage.Covers({0,0,2048,1024},2048,2048) &&
          coverage.Covers({0,1024,1024,2048},2048,2048))) {
        state_->completed_intermediates.insert(guest);
        state_->intermediate_coverage.erase(guest);
      }
    }
    if(graph.HasFloat24DepthResolve(guest) && state_->completed_intermediates.contains(guest) &&
       !state_->DecodeFloat24Resolve(guest,it->second.RawPtr())) {AbortScene();return false;}
    if(!BindOriginalAttachments()){AbortScene();return false;}
    return true;
  } catch(...) {AbortScene();return false;}
}
Diligent::ITextureView* DiligentSceneTargets::IntermediateColorSRV(
    uint32_t guest,OriginalResolvedView view) const noexcept {
  if(!state_ || !state_->completed_intermediates.contains(guest) ||
     view==OriginalResolvedView::Invalid)return nullptr;
  if(const auto depth=state_->depth_resolve_views.find(guest);depth!=state_->depth_resolve_views.end())
    return view==(state_->formats.original_graph.HasFloat24DepthResolve(guest)?OriginalResolvedView::DepthFloatRR11:OriginalResolvedView::DepthRR11)?depth->second.RawPtr():nullptr;
  if(view==OriginalResolvedView::DepthRR11 || view==OriginalResolvedView::DepthFloatRR11)return nullptr;
  if(view==OriginalResolvedView::BlueFirst) {
    const auto it=state_->blue_first_views.find(guest);
    return it==state_->blue_first_views.end()?nullptr:it->second.RawPtr();
  }
  const auto it=state_->intermediates.find(guest);
  return it!=state_->intermediates.end() && it->second ?
      it->second->GetDefaultView(Diligent::TEXTURE_VIEW_SHADER_RESOURCE) : nullptr;
}
Diligent::ITexture* DiligentSceneTargets::IntermediatePackedDepthTexture(uint32_t guest) const noexcept {
  if(!state_ || !state_->completed_intermediates.contains(guest) ||
     !state_->formats.original_graph.HasDepthResolve(guest))return nullptr;
  const auto found=state_->intermediates.find(guest);
  return found==state_->intermediates.end()?nullptr:found->second.RawPtr();
}
bool DiligentSceneTargets::ClearVerifiedOriginalXdk(
    const xdk::OriginalXdkClearF& source,native::Size guest) {
  if(state_)guest=ActiveSourceExtent(guest);
  if(!state_ || !state_->prepared || !state_->bound || state_->mrt_bound ||
     (!state_->color && (state_->active_color || !state_->formats.original_graph.active() ||
         (source.flags&~0x30u))) ||
     ((source.flags&0x30u) && !state_->depth_bound) ||
     !xdk::IsValidOriginalTargetClear(source,guest.width,guest.height))
    return false;
  if(state_->depth_bound && !state_->depth)return false;
  if(!EnsureOriginalSingleDrawTarget())return false;
  const bool mismatched_depth=state_->color && state_->depth_bound &&
      (state_->depth->GetDesc().Width!=state_->color->GetDesc().Width ||
       state_->depth->GetDesc().Height!=state_->color->GetDesc().Height ||
       state_->depth->GetDesc().SampleCount!=state_->color->GetDesc().SampleCount);
  if(mismatched_depth && (source.flags&0x30u))return false;
  const auto encoding=state_->formats.original_graph.DepthFormat(state_->active_depth,state_->formats.depth);
  if((source.flags&0x20u) && encoding!=NativeDepthFormat::D24S8 && encoding!=NativeDepthFormat::D24FS8)
    return false;
  // Apply the same encoding as the fragment shader to both full and
  // regional clears, without mutating the original captured ClearF.
  auto physical=source;
  // k_8_8_8_8_GAMMA targets are physically stored as linear RGBA16_UNORM.
  // XDK ClearF supplies the original gamma-domain 8-bit color, so decode RGB
  // before both the full-image and rectangular Vulkan clear. Alpha is not
  // gamma transformed. This is the same conversion used by Xenos PWL fetch.
  const auto color_encoding=state_->formats.original_graph.ColorFormat(
      state_->active_color,state_->formats.color);
  if((source.flags&1u) && color_encoding==NativeColorFormat::GammaRgba16Unorm) {
    for(uint32_t component=0;component<3u;++component)
      physical.color[component]=aot::OriginalXenosGammaToLinearReference(
          source.color[component]);
  }
  if((source.flags&0x10u) && encoding==NativeDepthFormat::D24FS8)
    physical.depth=xdk::Depth20e4ToHostD32(xdk::EncodeDepth20e4(source.depth,xdk::Depth20e4Rounding::NearestEven));
  // Validate both attachments before the first GPU clear so a missing depth
  // view cannot turn a combined original clear into a partial color clear.
  auto* color_view=(source.flags&1u) ?
      state_->color->GetDefaultView(Diligent::TEXTURE_VIEW_RENDER_TARGET) : nullptr;
  auto* depth_view=(source.flags&0x30u) ?
      state_->depth->GetDefaultView(Diligent::TEXTURE_VIEW_DEPTH_STENCIL) : nullptr;
  if(((source.flags&1u) && !color_view) ||
     ((source.flags&0x30u) && !depth_view))return false;
  try {
    if(!xdk::IsOriginalFullTargetClear(source,guest.width,guest.height)) {
      if(!state_->formats.original_graph.active())return false;
      const auto size=ActiveHostExtent();
      const auto& r=source.rect;
      const int32_t left=xdk::MapOriginalTexelEdge(r[0],guest.width,size.width);
      const int32_t top=xdk::MapOriginalTexelEdge(r[1],guest.height,size.height);
      const int32_t right=xdk::MapOriginalTexelEdge(r[2],guest.width,size.width);
      const int32_t bottom=xdk::MapOriginalTexelEdge(r[3],guest.height,size.height);
      if(left==right || top==bottom)return true; // no covered physical sample pixels
      const VkClearRect rect{{{left,top},{uint32_t(right-left),uint32_t(bottom-top)}},0,1};
      if(!state_->ClearRectangle(physical,color_view,depth_view,rect) || !BindOriginalAttachments()) {
        AbortScene();
        return false;
      }
      return true;
    }
    // Diligent's Vulkan depth/stencil clear may leave the active render pass
    // to perform an image clear. End the color+depth attachment scope first:
    // a depth-only ClearF after a color-only Draw must not invalidate or
    // discard the color attachment's stored pixels. Rebind the exact logical
    // EoR attachment selection only after all requested clears have finished.
    const bool suspend_color_for_depth_clear =
        state_->color && (source.flags&0x30u);
    if(suspend_color_for_depth_clear)
      state_->context->SetRenderTargets(0,nullptr,nullptr,
          Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    if(source.flags&1u) {
      // Bind only the consumed color attachment for this clear; the
      // original incompatible depth selection remains logically intact.
      if(mismatched_depth)
        state_->context->SetRenderTargets(1,&color_view,nullptr,
            Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      state_->context->ClearRenderTarget(
          color_view,physical.color.data(),
          Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    }
    if(source.flags&0x30u) {
      Diligent::CLEAR_DEPTH_STENCIL_FLAGS flags=Diligent::CLEAR_DEPTH_FLAG_NONE;
      if(source.flags&0x10u)flags|=Diligent::CLEAR_DEPTH_FLAG;
      if(source.flags&0x20u)flags|=Diligent::CLEAR_STENCIL_FLAG;
      state_->context->ClearDepthStencil(
          depth_view,flags,physical.depth,physical.stencil,
          Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    }
    if((suspend_color_for_depth_clear || mismatched_depth) &&
       !BindOriginalAttachments()) {
      AbortScene();
      return false;
    }
    return true;
  } catch (...) {
    // A clear may already have changed attachments or issued GPU writes.
    // Never leave a half-bound scene eligible for the next original Draw.
    AbortScene();
    return false;
  }
}
bool DiligentSceneTargets::ResolveScene() {
  if(!state_ || state_->open_plan || !state_->prepared || !state_->bound ||
     state_->mrt_bound || !state_->color || !state_->resolved)return false;
  const auto& graph=state_->formats.original_graph;
  if(graph.active() && state_->active_color!=graph.final_color)return false;
  try {
    state_->context->SetRenderTargets(0,nullptr,nullptr,Diligent::RESOURCE_STATE_TRANSITION_MODE_NONE);
    state_->bound=false;
    state_->physical_mrt_count=0;
    if(state_->samples>1) {
      const auto transfer=PlanNativeImageTransfer(TransferImage(state_->color->GetDesc()),
          TransferImage(state_->resolved->GetDesc()),std::nullopt,false);
      if(!transfer || transfer->op!=NativeTransferOp::Resolve ||
         !SubmitNativeImageTransfer(state_->device.RawPtr(),state_->context.RawPtr(),state_->color.RawPtr(),
            state_->resolved.RawPtr(),*transfer)) {AbortScene();return false;}
    }
    state_->ready=true;
    state_->prepared=false; // require fresh frame validation before next BeginScene
    return true;
  } catch (...) {AbortScene();return false;}
}
Diligent::ITextureView* DiligentSceneTargets::ResolvedColorSRV() const noexcept {
  return state_ && state_->ready && state_->resolved ?
     state_->resolved->GetDefaultView(Diligent::TEXTURE_VIEW_SHADER_RESOURCE) : nullptr;
}
} // namespace hulk::eor::gpu
