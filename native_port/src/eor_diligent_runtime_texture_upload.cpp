#include "eor_diligent_texture_residency.h"
#include "RenderDevice.h"
#include "Texture.h"
#include "TextureView.h"
#include <stdexcept>
#include <vector>

namespace hulk::eor::gpu {
std::shared_ptr<const UploadedEorTexture> UploadOriginalRuntimePixelImage(
    Diligent::IRenderDevice* device,const xdk::RuntimePixelImage& image,
    OriginalTextureViewKind view) {
  using namespace Diligent;
  const bool one_dimensional=view==OriginalTextureViewKind::Native1D;
  if(!device || (view!=OriginalTextureViewKind::Native2D && !one_dimensional) ||
     (one_dimensional && !xdk::IsOriginalRuntime1DRow(image.fetch)) ||
     !xdk::MatchesRuntimePixelImage(image,image.guest_object,image.fetch))
    throw std::invalid_argument("Runtime pixel image capture inconsistent");
  TEXTURE_FORMAT format=TEX_FORMAT_UNKNOWN;
  switch(image.format) {
    case 2:format=TEX_FORMAT_R8_UNORM;break;
    case 6:format=(image.fetch[3]&0x7ffffu)==0xd10u ? TEX_FORMAT_RGBA8_UNORM : TEX_FORMAT_BGRA8_UNORM;break;
    case 18:format=TEX_FORMAT_BC1_UNORM;break;
    case 19:format=TEX_FORMAT_BC2_UNORM;break;
    case 20:format=TEX_FORMAT_BC3_UNORM;break;
    case 29:format=TEX_FORMAT_RGBA16_FLOAT;break;
    default:throw std::invalid_argument("Runtime pixel format unsupported");
  }
  if(one_dimensional && !image.lower_mips.empty())
    throw std::invalid_argument("Original runtime 1D row unexpectedly has lower mip levels");
  // Every real guest level is uploaded separately. Do not synthesize a
  // lower mip from the base image: the XDK fetch has already supplied the
  // exact address/layout and CaptureRuntimePixelImage retained those bytes.
  std::vector<std::vector<std::byte>> expanded;
  std::vector<TextureSubResData> subresources;
  subresources.reserve(1u+image.lower_mips.size());
  const bool opaque_alpha=xdk::RuntimePixelOpaqueAlpha(image);
  const auto append=[&](const std::vector<std::byte>& pixels,uint32_t row_pitch) {
    TextureSubResData sub{};
    sub.pData=pixels.data();sub.Stride=row_pitch;
    if(opaque_alpha) {
      expanded.push_back(pixels);
      for(size_t i=3;i<expanded.back().size();i+=4)expanded.back()[i]=std::byte{255};
      sub.pData=expanded.back().data();
    }
    subresources.push_back(sub);
  };
  append(image.pixels,image.row_pitch);
  for(const auto& mip:image.lower_mips)append(mip.pixels,mip.row_pitch);
  TextureDesc desc{};
  desc.Name="Original EoR captured runtime pixel mip chain";
  desc.Type=one_dimensional?RESOURCE_DIM_TEX_1D:RESOURCE_DIM_TEX_2D;
  desc.Width=image.width;desc.Height=image.height;
  desc.Format=format;desc.ArraySize=1;
  desc.MipLevels=static_cast<Uint32>(subresources.size());desc.SampleCount=1;
  desc.Usage=USAGE_IMMUTABLE;desc.BindFlags=BIND_SHADER_RESOURCE;
  TextureData data{};data.pSubResources=subresources.data();
  data.NumSubresources=static_cast<Uint32>(subresources.size());
  UploadedEorTexture result;
  result.original_runtime_texture_guest_object=image.guest_object;
  result.original_runtime_fetch=image.fetch;result.original_mip_levels=desc.MipLevels;
  result.view_kind=view;
  device->CreateTexture(desc,&data,&result.host_texture);
  if(format==TEX_FORMAT_R8_UNORM && !result.InitializeReplicatedR8View())
    throw std::runtime_error("Native runtime R8 replicated view unavailable");
  if(!result.host_texture || !result.SRV())
    throw std::runtime_error("Cannot upload captured original runtime pixels");
  return std::make_shared<const UploadedEorTexture>(std::move(result));
}
} // namespace hulk::eor::gpu
