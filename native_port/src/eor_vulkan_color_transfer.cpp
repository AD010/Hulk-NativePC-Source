#include "eor_vulkan_color_transfer.h"
#include "eor_native_present_contract.h"
#include "RenderDeviceVk.h"
#include "TextureVk.h"
#include "TextureView.h"
#include "Shader.h"
#include "ShaderResourceBinding.h"
#include "eor_native_spatial_aa.h"
#include "eor_native_xenos_gamma_present.h"
#include "eor_native_sample_relayout_spirv.h"

namespace hulk::eor::gpu {
using namespace Diligent;
bool VulkanColorTransfer::Initialize(IRenderDevice* device,IDeviceContext* context) {
  if(!device || !context)return false;
  RefCntAutoPtr<IRenderDeviceVk> vk_device(device,IID_RenderDeviceVk);
  if(!vk_device || !vkGetInstanceProcAddr)return false;
  RefCntAutoPtr<IDeviceContextVk> vk_context(context,IID_DeviceContextVk);
  if(!vk_context)return false;
  const auto instance=vk_device->GetVkInstance();
  const auto get_device=reinterpret_cast<PFN_vkGetDeviceProcAddr>(
      vkGetInstanceProcAddr(instance,"vkGetDeviceProcAddr"));
  const auto properties=reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(
      vkGetInstanceProcAddr(instance,"vkGetPhysicalDeviceFormatProperties"));
  const auto image_properties=
      reinterpret_cast<PFN_vkGetPhysicalDeviceImageFormatProperties>(
          vkGetInstanceProcAddr(instance,"vkGetPhysicalDeviceImageFormatProperties"));
  if(!properties || !get_device)return false;
  VkFormatProperties rgba{},bgra{},gamma16{};
  properties(vk_device->GetVkPhysicalDevice(),VK_FORMAT_R8G8B8A8_UNORM,&rgba);
  properties(vk_device->GetVkPhysicalDevice(),VK_FORMAT_B8G8R8A8_UNORM,&bgra);
  properties(vk_device->GetVkPhysicalDevice(),VK_FORMAT_R16G16B16A16_UNORM,&gamma16);
  blit_=reinterpret_cast<PFN_vkCmdBlitImage>(get_device(vk_device->GetVkDevice(),"vkCmdBlitImage"));
  rgba_=rgba.optimalTilingFeatures;
  bgra_=bgra.optimalTilingFeatures;

  // Query the combined usage that the actual gamma working images need.
  // In addition to being color attachments they are sampled by the post-blend
  // PWL resolve/present shader; MSAA scenes also resolve the same format.
  VkImageFormatProperties gamma_image{};
  VkResult gamma_image_result=VK_ERROR_FORMAT_NOT_SUPPORTED;
  if(image_properties) {
    const VkImageUsageFlags usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
        VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    gamma_image_result=image_properties(vk_device->GetVkPhysicalDevice(),
        VK_FORMAT_R16G16B16A16_UNORM,VK_IMAGE_TYPE_2D,VK_IMAGE_TILING_OPTIMAL,
        usage,0u,&gamma_image);
  }
  const auto features=gamma16.optimalTilingFeatures;
  gamma_target_caps_={
      (features&VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT)!=0u,
      (features&VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT)!=0u,
      (features&VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)!=0u,
      gamma_image_result==VK_SUCCESS,
      gamma_image_result==VK_SUCCESS?gamma_image.sampleCounts:0u};
  device_=device;
  context_=std::move(vk_context);
  return true;
}
bool VulkanColorTransfer::SupportsXenosGammaTarget(uint32_t samples) const noexcept {
  return hulk::eor::gpu::SupportsXenosGammaTarget(gamma_target_caps_,samples);
}
bool VulkanColorTransfer::DrawSpatialAa(ITextureView* source,ITextureView* destination) {
  const auto& desc=destination->GetTexture()->GetDesc();
  auto& pso=spatial_pipelines_[desc.Format==TEX_FORMAT_BGRA8_UNORM?1u:0u];
  if(!pso) {
    const auto make_shader=[&](const uint32_t* words,size_t bytes,SHADER_TYPE type) {
      ShaderCreateInfo ci{};
      ci.Desc.Name="Hulk native spatial AA";
      ci.Desc.ShaderType=type;ci.Desc.UseCombinedTextureSamplers=false;
      ci.EntryPoint="main";ci.ByteCode=words;ci.ByteCodeSize=bytes;
      RefCntAutoPtr<IShader> shader;
      device_->CreateShader(ci,&shader);
      if(shader && shader->GetStatus(true)!=SHADER_STATUS_READY)shader.Release();
      return shader;
    };
    const auto code=BuildNativeSpatialAaSpirv();
    auto vs=make_shader(relayout::kRelayoutVS,sizeof(relayout::kRelayoutVS),SHADER_TYPE_VERTEX);
    auto ps=make_shader(code.data(),code.size()*sizeof(uint32_t),SHADER_TYPE_PIXEL);
    if(!vs || !ps)return false;
    GraphicsPipelineStateCreateInfo ci{};
    ci.PSODesc.Name="Hulk native spatial AA";
    ci.PSODesc.PipelineType=PIPELINE_TYPE_GRAPHICS;
    ci.PSODesc.ResourceLayout.DefaultVariableType=SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
    ci.pVS=vs;ci.pPS=ps;
    auto& g=ci.GraphicsPipeline;
    g.PrimitiveTopology=PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    g.RasterizerDesc.CullMode=CULL_MODE_NONE;
    g.DepthStencilDesc.DepthEnable=false;g.DepthStencilDesc.DepthWriteEnable=false;
    g.DepthStencilDesc.StencilEnable=false;
    g.NumRenderTargets=1;g.RTVFormats[0]=desc.Format;g.SmplDesc.Count=1;
    RefCntAutoPtr<IPipelineState> created;
    device_->CreateGraphicsPipelineState(ci,&created);
    if(!created || created->GetStatus(true)!=PIPELINE_STATE_STATUS_READY)return false;
    pso=std::move(created);
  }
  // All shader/PSO/binding checks precede the first GPU mutation. No
  // readback, guest surface, upscale, second Present or self-sampling.
  RefCntAutoPtr<IShaderResourceBinding> binding;
  pso->CreateShaderResourceBinding(&binding,true);
  if(!binding)return false;
  auto* variable=binding->GetVariableByName(SHADER_TYPE_PIXEL,"Source");
  if(!variable)return false;
  variable->Set(source);
  context_->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
  context_->SetRenderTargets(1,&destination,nullptr,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  const Viewport viewport{0.f,0.f,float(desc.Width),float(desc.Height),0.f,1.f};
  const Rect clip{0,0,int(desc.Width),int(desc.Height)};
  context_->SetViewports(1,&viewport,desc.Width,desc.Height);
  context_->SetScissorRects(1,&clip,desc.Width,desc.Height);
  context_->SetPipelineState(pso);
  context_->CommitShaderResources(binding,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  context_->Draw(DrawAttribs{3,DRAW_FLAG_NONE});
  context_->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
  return true;
}
bool VulkanColorTransfer::DrawXenosGammaPresent(
    ITextureView* source,ITextureView* destination,const NativeTransferRegion& region) {
  if(!device_ || !context_ || !source || !destination)return false;
  auto* src=source->GetTexture();
  auto* dst=destination->GetTexture();
  if(!src || !dst || src==dst)return false;
  const auto& source_desc=src->GetDesc();
  const auto& destination_desc=dst->GetDesc();
  const auto& source_view=source->GetDesc();
  const auto& destination_view=destination->GetDesc();
  if(source_desc.Type!=RESOURCE_DIM_TEX_2D ||
     destination_desc.Type!=RESOURCE_DIM_TEX_2D ||
     source_desc.Format!=TEX_FORMAT_RGBA16_UNORM ||
     source_view.Format!=TEX_FORMAT_RGBA16_UNORM ||
     source_view.ViewType!=TEXTURE_VIEW_SHADER_RESOURCE ||
     (destination_desc.Format!=TEX_FORMAT_RGBA8_UNORM &&
      destination_desc.Format!=TEX_FORMAT_BGRA8_UNORM) ||
     destination_view.Format!=destination_desc.Format ||
     destination_view.ViewType!=TEXTURE_VIEW_RENDER_TARGET ||
     (source_desc.SampleCount!=1u && source_desc.SampleCount!=2u &&
      source_desc.SampleCount!=4u && source_desc.SampleCount!=8u) ||
     destination_desc.SampleCount!=1u ||
     source_desc.ArraySize!=1u || destination_desc.ArraySize!=1u ||
     source_desc.MipLevels!=1u || destination_desc.MipLevels!=1u ||
     source_view.MostDetailedMip || source_view.NumMipLevels!=1u ||
     source_view.FirstArraySlice || source_view.NumArraySlices!=1u ||
     destination_view.MostDetailedMip || destination_view.NumMipLevels!=1u ||
     destination_view.FirstArraySlice || destination_view.NumArraySlices!=1u)
    return false;

  const auto& s=region.source;
  const auto& d=region.destination;
  if(s[0]>=s[2] || s[1]>=s[3] ||
     s[2]>source_desc.Width || s[3]>source_desc.Height ||
     uint64_t(d[0])+s[2]-s[0]>destination_desc.Width ||
     uint64_t(d[1])+s[3]-s[1]>destination_desc.Height)
    return false;
  const int64_t delta_x=int64_t(s[0])-int64_t(d[0]);
  const int64_t delta_y=int64_t(s[1])-int64_t(d[1]);
  if(delta_x<INT32_MIN || delta_x>INT32_MAX ||
     delta_y<INT32_MIN || delta_y>INT32_MAX)return false;
  const auto key=std::make_tuple(int32_t(delta_x),int32_t(delta_y),
      uint32_t(destination_desc.Format),source_desc.SampleCount);
  auto cached=gamma_present_pipelines_.find(key);
  RefCntAutoPtr<IPipelineState> pso;
  if(cached!=gamma_present_pipelines_.end()) {
    pso=cached->second;
  } else {
    // Keep the specialized program cache bounded. A region key is just a
    // source-to-destination pixel translation, not per-frame surface state.
    if(gamma_present_pipelines_.size()>=64u)return false;
    const auto make_shader=[&](const uint32_t* words,size_t bytes,SHADER_TYPE type) {
      ShaderCreateInfo ci{};
      ci.Desc.Name="Hulk Xenos gamma region transfer";
      ci.Desc.ShaderType=type;ci.Desc.UseCombinedTextureSamplers=false;
      ci.EntryPoint="main";ci.ByteCode=words;ci.ByteCodeSize=bytes;
      RefCntAutoPtr<IShader> shader;
      device_->CreateShader(ci,&shader);
      if(shader && shader->GetStatus(true)!=SHADER_STATUS_READY)shader.Release();
      return shader;
    };
    const auto code=BuildNativeXenosGammaPresentSpirv(
        int32_t(delta_x),int32_t(delta_y),source_desc.SampleCount);
    if(code.empty())return false;
    auto vs=make_shader(relayout::kRelayoutVS,sizeof(relayout::kRelayoutVS),SHADER_TYPE_VERTEX);
    auto ps=make_shader(code.data(),code.size()*sizeof(uint32_t),SHADER_TYPE_PIXEL);
    if(!vs || !ps)return false;
    GraphicsPipelineStateCreateInfo ci{};
    ci.PSODesc.Name="Hulk Xenos gamma region transfer";
    ci.PSODesc.PipelineType=PIPELINE_TYPE_GRAPHICS;
    ci.PSODesc.ResourceLayout.DefaultVariableType=SHADER_RESOURCE_VARIABLE_TYPE_MUTABLE;
    ci.pVS=vs;ci.pPS=ps;
    auto& g=ci.GraphicsPipeline;
    g.PrimitiveTopology=PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    g.RasterizerDesc.CullMode=CULL_MODE_NONE;
    g.DepthStencilDesc.DepthEnable=false;g.DepthStencilDesc.DepthWriteEnable=false;
    g.DepthStencilDesc.StencilEnable=false;
    g.NumRenderTargets=1;g.RTVFormats[0]=destination_desc.Format;g.SmplDesc.Count=1;
    RefCntAutoPtr<IPipelineState> created;
    device_->CreateGraphicsPipelineState(ci,&created);
    if(!created || created->GetStatus(true)!=PIPELINE_STATE_STATUS_READY)return false;
    const auto inserted=gamma_present_pipelines_.emplace(key,created);
    if(!inserted.second)return false;
    pso=std::move(created);
  }

  // All shader, PSO and binding requirements precede the first attachment
  // mutation. The viewport/scissor write only the mapped destination region;
  // previously resolved regions in the same image remain untouched.
  RefCntAutoPtr<IShaderResourceBinding> binding;
  pso->CreateShaderResourceBinding(&binding,true);
  if(!binding)return false;
  auto* variable=binding->GetVariableByName(SHADER_TYPE_PIXEL,"Source");
  if(!variable)return false;
  variable->Set(source);
  context_->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
  context_->SetRenderTargets(1,&destination,nullptr,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  const auto width=s[2]-s[0],height=s[3]-s[1];
  const Viewport viewport{float(d[0]),float(d[1]),float(width),float(height),0.f,1.f};
  const Rect clip{int32_t(d[0]),int32_t(d[1]),
      int32_t(uint64_t(d[0])+width),int32_t(uint64_t(d[1])+height)};
  context_->SetViewports(1,&viewport,destination_desc.Width,destination_desc.Height);
  context_->SetScissorRects(1,&clip,destination_desc.Width,destination_desc.Height);
  context_->SetPipelineState(pso);
  context_->CommitShaderResources(binding,RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  context_->Draw(DrawAttribs{3,DRAW_FLAG_NONE});
  context_->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
  return true;
}
bool VulkanColorTransfer::CopyXenosGammaRegion(
    ITextureView* source,ITextureView* destination,const NativeTransferRegion& region) {
  if(!context_ || !source || !destination)return false;
  auto* src=source->GetTexture();
  auto* dst=destination->GetTexture();
  if(!src || !dst || src==dst ||
     src->GetState()==RESOURCE_STATE_UNKNOWN ||
     src->GetState()==RESOURCE_STATE_UNDEFINED)return false;
  RefCntAutoPtr<ITextureVk> input(src,IID_TextureVk),output(dst,IID_TextureVk);
  if(!input || !output || !input->GetVkImage() || !output->GetVkImage() ||
     input->GetVkImage()==output->GetVkImage())return false;
  return DrawXenosGammaPresent(source,destination,region);
}
bool VulkanColorTransfer::Copy(ITextureView* source,ITextureView* destination,bool spatial_aa) {
  spatial_aa_applied_=false;
  spatial_aa_unavailable_=false;
  if(!context_ || !source || !destination)return false;
  auto* src=source->GetTexture();
  auto* dst=destination->GetTexture();
  if(!src || !dst || src->GetDesc().Type!=RESOURCE_DIM_TEX_2D ||
     dst->GetDesc().Type!=RESOURCE_DIM_TEX_2D)return false;
  const auto surface=[](ITextureView* view) {
    const auto& t=view->GetTexture()->GetDesc();
    const auto& v=view->GetDesc();
    return NativeColorSurface{t.Width,t.Height,uint32_t(t.Format),uint32_t(v.Format),
        t.SampleCount,t.ArraySize,t.MipLevels,v.ViewType==TEXTURE_VIEW_SHADER_RESOURCE,
        v.ViewType==TEXTURE_VIEW_RENDER_TARGET,
        v.MostDetailedMip,v.NumMipLevels,v.FirstArraySlice,v.NumArraySlices};
  };
  const auto from=surface(source),to=surface(destination);
  const auto linear8=[](uint32_t format) {
    return format==TEX_FORMAT_RGBA8_UNORM || format==TEX_FORMAT_BGRA8_UNORM;
  };
  const bool gamma16_to_eight=from.format==TEX_FORMAT_RGBA16_UNORM &&
      from.format==from.view_format && linear8(to.format) && to.format==to.view_format;
  const auto path=SelectNativeColorPresentPath(from,to,src==dst,
      linear8(from.format) && linear8(to.format) &&
      from.format==from.view_format && to.format==to.view_format,
      gamma16_to_eight);
  if(path==NativeColorPresentPath::Reject)return false;
  // Distinct interface objects may still wrap the same underlying VkImage.
  // Never submit a copy/blit with overlapping source and destination images.
  RefCntAutoPtr<ITextureVk> input(src,IID_TextureVk),output(dst,IID_TextureVk);
  if(!input || !output || !input->GetVkImage() || !output->GetVkImage() ||
     (src!=dst && input->GetVkImage()==output->GetVkImage()))return false;
  if(src->GetState()==RESOURCE_STATE_UNKNOWN ||
     src->GetState()==RESOURCE_STATE_UNDEFINED)return false;
  // A newly allocated Resolve destination legitimately has UNKNOWN state:
  // the fullscreen conversion pass establishes its first COLOR_ATTACHMENT
  // use through Diligent's transition path. Other transfer modes still
  // require an already tracked destination image.
  if((dst->GetState()==RESOURCE_STATE_UNKNOWN ||
      dst->GetState()==RESOURCE_STATE_UNDEFINED) &&
     path!=NativeColorPresentPath::XenosGammaEncode)return false;
  if(path==NativeColorPresentPath::XenosGammaEncode) {
    const NativeTransferRegion full{{0u,0u,from.width,from.height},{0u,0u}};
    return DrawXenosGammaPresent(source,destination,full);
  }
  if(spatial_aa && path!=NativeColorPresentPath::AlreadyBackbuffer &&
     linear8(from.format) && linear8(to.format) &&
     from.format==from.view_format && to.format==to.view_format) {
    // DrawSpatialAa returns false ONLY before GPU recording begins.
    // If shader admission is unavailable, keep the exact native output,
    // not a rejected frame. Exceptions after recording propagate and
    // must never cause a second submission. Expose actual mode below.
    if(DrawSpatialAa(source,destination)) {
      spatial_aa_applied_=true;return true;
    }
    // Only an admitted pass that fails before recording is unavailable.
    // A frame already in its backbuffer never attempted the pass.
    spatial_aa_unavailable_=true;
  }
  context_->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
  if(path==NativeColorPresentPath::AlreadyBackbuffer)return true;
  if(path==NativeColorPresentPath::ExactCopy) {
    context_->CopyTexture({src,RESOURCE_STATE_TRANSITION_MODE_TRANSITION,
                           dst,RESOURCE_STATE_TRANSITION_MODE_TRANSITION});
    return true;
  }
  const auto features=[this](uint32_t format) {
    return format==TEX_FORMAT_RGBA8_UNORM?rgba_:bgra_;
  };
  if(!blit_ || !(features(from.format)&VK_FORMAT_FEATURE_BLIT_SRC_BIT) ||
     !(features(to.format)&VK_FORMAT_FEATURE_BLIT_DST_BIT))
    return false;
  // Keep layout tracking in Diligent. GetVkCommandBuffer flushes the barriers.
  StateTransitionDesc barriers[]{
      {src,RESOURCE_STATE_UNKNOWN,RESOURCE_STATE_COPY_SOURCE,STATE_TRANSITION_FLAG_UPDATE_STATE},
      {dst,RESOURCE_STATE_UNKNOWN,RESOURCE_STATE_COPY_DEST,STATE_TRANSITION_FLAG_UPDATE_STATE}};
  context_->TransitionResourceStates(2,barriers);
  // The pinned Diligent context guarantees a submitted command buffer and
  // flushes pending barriers here. Verify the tracked layouts before raw blit.
  if(input->GetLayout()!=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL ||
     output->GetLayout()!=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)return false;
  const auto commands=context_->GetVkCommandBuffer();
  if(!commands)return false;
  VkImageBlit region{};
  region.srcSubresource=region.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  region.srcOffsets[1]=region.dstOffsets[1]={int32_t(from.width),int32_t(from.height),1};
  blit_(commands,input->GetVkImage(),VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        output->GetVkImage(),VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&region,VK_FILTER_NEAREST);
  return true;
}
}
