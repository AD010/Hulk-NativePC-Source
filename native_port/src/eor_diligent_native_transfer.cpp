#include "eor_diligent_native_transfer.h"
#include "DeviceContext.h"
#include "Texture.h"
namespace hulk::eor::gpu {
NativeTransferImage TransferImage(const Diligent::TextureDesc& desc) noexcept {
  return {desc.Width,desc.Height,desc.SampleCount,static_cast<uint32_t>(desc.Format)};
}
// The Vulkan submission boundary accepts physical images/regions only.
// Original texture rectangles and Xbox state are decoded before this call.
bool SubmitNativeImageTransfer(Diligent::IDeviceContext* context,
    Diligent::ITexture* source,Diligent::ITexture* destination,
    Diligent::ITexture* scratch,const NativeImageTransfer& transfer) {
  using namespace Diligent;
  if(!context || !source || !destination || source==destination)return false;
  const auto valid=[](const TextureDesc& d) {
    return d.Type==RESOURCE_DIM_TEX_2D && d.ArraySize==1u && d.MipLevels==1u;
  };
  if(!valid(source->GetDesc()) || !valid(destination->GetDesc()))return false;
  const auto verified=PlanNativeImageTransfer(TransferImage(source->GetDesc()),
      TransferImage(destination->GetDesc()),transfer.region,false,
      transfer.op==NativeTransferOp::CopyResolvedScratch);
  if(!verified || verified->op!=transfer.op || verified->whole_images!=transfer.whole_images)
    return false;
  if(transfer.UsesScratch() && (!scratch || scratch==source || scratch==destination || !valid(scratch->GetDesc()) ||
     !NativeTransferScratchMatches(TransferImage(source->GetDesc()),TransferImage(scratch->GetDesc()))))
    return false;
  if(transfer.Resolves()) {
    ResolveTextureSubresourceAttribs args{};
    args.Format=source->GetDesc().Format;
    args.SrcTextureTransitionMode=RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
    args.DstTextureTransitionMode=RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
    context->ResolveTextureSubresource(source,transfer.UsesScratch()?scratch:destination,args);
  }
  if(transfer.Copies()) {
    CopyTextureAttribs args{};
    args.pSrcTexture=transfer.UsesScratch()?scratch:source;args.pDstTexture=destination;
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
