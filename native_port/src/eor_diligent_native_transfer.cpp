#include "eor_diligent_native_transfer.h"
#include "DeviceContext.h"
#include "Texture.h"
#include "volk.h"
#include "RenderDeviceVk.h"
#include "DeviceContextVk.h"
#include "TextureVk.h"
#include "RefCntAutoPtr.hpp"
namespace hulk::eor::gpu {
NativeTransferImage TransferImage(const Diligent::TextureDesc& desc) noexcept {
  return {desc.Width,desc.Height,desc.SampleCount,static_cast<uint32_t>(desc.Format)};
}
namespace {
bool ResolveNativeColorRegion(Diligent::IRenderDevice* device,Diligent::IDeviceContext* context,
    Diligent::ITexture* source,Diligent::ITexture* destination,const NativeTransferRegion& region) {
  using namespace Diligent;
  // Same format and usage class as the existing full color Resolve.
  // Diligent allocates TRANSFER_SRC and TRANSFER_DST for these images.
  const auto format=source->GetDesc().Format;
  if(!device || (format!=TEX_FORMAT_RGBA8_UNORM &&
      format!=TEX_FORMAT_RGBA16_UNORM && format!=TEX_FORMAT_RGBA16_FLOAT) ||
     source->GetState()==RESOURCE_STATE_UNKNOWN || source->GetState()==RESOURCE_STATE_UNDEFINED ||
     destination->GetState()==RESOURCE_STATE_UNKNOWN)return false;
  RefCntAutoPtr<IRenderDeviceVk> vk_device(device,IID_RenderDeviceVk);
  RefCntAutoPtr<IDeviceContextVk> vk_context(context,IID_DeviceContextVk);
  RefCntAutoPtr<ITextureVk> src(source,IID_TextureVk),dst(destination,IID_TextureVk);
  if(!vk_device || !vk_context || !src || !dst || !src->GetVkImage() || !dst->GetVkImage() ||
     src->GetVkImage()==dst->GetVkImage() || !vkGetInstanceProcAddr)return false;
  const auto get_device=reinterpret_cast<PFN_vkGetDeviceProcAddr>(
      vkGetInstanceProcAddr(vk_device->GetVkInstance(),"vkGetDeviceProcAddr"));
  if(!get_device)return false;
  const auto resolve=reinterpret_cast<PFN_vkCmdResolveImage>(
      get_device(vk_device->GetVkDevice(),"vkCmdResolveImage"));
  if(!resolve)return false;
  // Match the pinned DeviceContextVkImpl::ResolveTextureSubresource
  // states. TransitionTextureState also inserts barriers after writes
  // to the same destination; GetVkCommandBuffer flushes these barriers
  // and EnsureVkCmdBuffer marks the buffer nonempty for submission.
  const StateTransitionDesc barriers[]{
      {source,RESOURCE_STATE_UNKNOWN,RESOURCE_STATE_RESOLVE_SOURCE,STATE_TRANSITION_FLAG_UPDATE_STATE},
      {destination,RESOURCE_STATE_UNKNOWN,RESOURCE_STATE_RESOLVE_DEST,STATE_TRANSITION_FLAG_UPDATE_STATE}};
  context->TransitionResourceStates(2,barriers);
  if(src->GetLayout()!=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL ||
     dst->GetLayout()!=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL)return false;
  const auto commands=vk_context->GetVkCommandBuffer();
  if(!commands)return false;
  const auto& a=region.source;const auto& d=region.destination;
  VkImageResolve area{};
  area.srcSubresource=area.dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
  area.srcOffset={int32_t(a[0]),int32_t(a[1]),0};
  area.dstOffset={int32_t(d[0]),int32_t(d[1]),0};
  area.extent={a[2]-a[0],a[3]-a[1],1};
  resolve(commands,src->GetVkImage(),VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
      dst->GetVkImage(),VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&area);
  return true;
}
} // namespace
// The Vulkan submission boundary accepts physical images/regions only.
// Original texture rectangles and Xbox state are decoded before this call.
bool SubmitNativeImageTransfer(Diligent::IRenderDevice* device,Diligent::IDeviceContext* context,
    Diligent::ITexture* source,Diligent::ITexture* destination,
    const NativeImageTransfer& transfer) {
  using namespace Diligent;
  if(!context || !source || !destination || source==destination)return false;
  const auto valid=[](const TextureDesc& d) {
    return d.Type==RESOURCE_DIM_TEX_2D && d.ArraySize==1u && d.MipLevels==1u;
  };
  if(!valid(source->GetDesc()) || !valid(destination->GetDesc()))return false;
  // Use the real host format, not a guest tile or caller-supplied aspect.
  // All independently allocated scene colors/depths use these formats.
  bool packed_depth=false;
  switch(source->GetDesc().Format) {
    case TEX_FORMAT_RGBA8_UNORM:
    case TEX_FORMAT_RGBA16_UNORM:
    case TEX_FORMAT_RGBA16_FLOAT: break;
    case TEX_FORMAT_D24_UNORM_S8_UINT:
    case TEX_FORMAT_D32_FLOAT_S8X24_UINT:
    case TEX_FORMAT_D32_FLOAT: packed_depth=true;break;
    default:return false;
  }
  const auto verified=PlanNativeImageTransfer(TransferImage(source->GetDesc()),
      TransferImage(destination->GetDesc()),transfer.region,packed_depth);
  if(!verified || *verified!=transfer)return false;
  if(transfer.op==NativeTransferOp::Resolve) {
    if(!transfer.whole_images)return ResolveNativeColorRegion(device,context,source,destination,transfer.region);
    ResolveTextureSubresourceAttribs args{};
    args.Format=source->GetDesc().Format;
    args.SrcTextureTransitionMode=RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
    args.DstTextureTransitionMode=RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
    context->ResolveTextureSubresource(source,destination,args);
  } else {
    CopyTextureAttribs args{};
    args.pSrcTexture=source;args.pDstTexture=destination;
    Box box{};
    if(!transfer.whole_images) {
      const auto& r=transfer.region.source;
      box=Box{r[0],r[2],r[1],r[3]};
      args.pSrcBox=&box;
      args.DstX=transfer.region.destination[0];args.DstY=transfer.region.destination[1];
    }
    args.SrcTextureTransitionMode=RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
    args.DstTextureTransitionMode=RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
    context->CopyTexture(args);
  }
  return true;
}
} // namespace hulk::eor::gpu
