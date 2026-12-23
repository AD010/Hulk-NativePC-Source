#include "eor_diligent_pc_dds_upload.h"
#include "RenderDevice.h"
#include "Texture.h"
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>
namespace hulk::eor::gpu {
namespace {
Diligent::TEXTURE_FORMAT HostFormat(uint32_t dxgi,NativePcTextureColorSpace color_space) {
 using namespace Diligent;
 const bool srgb=color_space==NativePcTextureColorSpace::SRGB;
 switch(dxgi) {
  case 71:return srgb?TEX_FORMAT_BC1_UNORM_SRGB:TEX_FORMAT_BC1_UNORM;
  case 74:return srgb?TEX_FORMAT_BC2_UNORM_SRGB:TEX_FORMAT_BC2_UNORM;
  case 77:return srgb?TEX_FORMAT_BC3_UNORM_SRGB:TEX_FORMAT_BC3_UNORM;
  case 80:
   if(srgb)throw std::invalid_argument("BC4 native PC texture is linear");
   return TEX_FORMAT_BC4_UNORM;
  case 83:
   if(srgb)throw std::invalid_argument("BC5 native PC texture is linear");
   return TEX_FORMAT_BC5_UNORM;
  case 87:return srgb?TEX_FORMAT_BGRA8_UNORM_SRGB:TEX_FORMAT_BGRA8_UNORM;
  case 10:
   if(srgb)throw std::invalid_argument("RGBA16F native PC texture is linear");
   return TEX_FORMAT_RGBA16_FLOAT;
  case 28:
   if(srgb)throw std::invalid_argument("R8 native PC texture is linear");
   return TEX_FORMAT_R8_UNORM;
  default:throw std::invalid_argument("Unsupported DXGI format in native PC texture upload");
 }
}
}
NativePcUploadedTexture UploadNativePcDdsTexture(
    Diligent::IRenderDevice* host_device,textures::NativePcDdsImage image,
    NativePcTextureColorSpace color_space,NativePcTextureViewKind view_kind) {
 using namespace Diligent;
 if(!host_device || !image.hash || color_space==NativePcTextureColorSpace::Unknown ||
    (view_kind!=NativePcTextureViewKind::Texture2D &&
     view_kind!=NativePcTextureViewKind::Cube))
  throw std::invalid_argument("Native PC texture upload identity/color space/view invalid");
 if(host_device->GetDeviceInfo().Type!=RENDER_DEVICE_TYPE_VULKAN)
  throw std::invalid_argument("Native PC texture uploads require the Vulkan host device");
 const uint32_t expected_hash=image.hash,expected_dxgi=image.dxgi_format,
  expected_width=image.width,expected_height=image.height,
  expected_mips=image.mip_levels,expected_faces=image.face_count;
 auto checked=textures::DecodeNativePcDds(expected_hash,std::move(image.bytes));
 if(checked.dxgi_format!=expected_dxgi || checked.width!=expected_width ||
    checked.height!=expected_height || checked.mip_levels!=expected_mips ||
    checked.face_count!=expected_faces)
  throw std::invalid_argument("Native PC texture metadata disagrees with its DDS header");
 const bool cube=checked.face_count==6u;
 if((view_kind==NativePcTextureViewKind::Cube)!=cube)
  throw std::invalid_argument("Native PC cube/2D SRV does not match source image dimension");
 if(checked.subresources.empty() ||
    checked.subresources.size()!=size_t(checked.face_count)*checked.mip_levels ||
    checked.subresources.size()>std::numeric_limits<Uint32>::max())
  throw std::invalid_argument("Native PC texture mip chain is incomplete");
 const auto format=HostFormat(checked.dxgi_format,color_space);
 std::vector<TextureSubResData> subresources;
 subresources.reserve(checked.subresources.size());
 for(const auto& mip:checked.subresources) {
  if(mip.offset>checked.bytes.size() || mip.size>checked.bytes.size()-mip.offset ||
     mip.offset>std::numeric_limits<size_t>::max())
   throw std::invalid_argument("Native PC texture mip range overflow");
  TextureSubResData part{};
  part.pData=checked.bytes.data()+static_cast<size_t>(mip.offset);
  part.Stride=mip.row_pitch_bytes;
  subresources.push_back(part);
 }
 TextureDesc desc{};
 desc.Name=cube?"Native PC EoR environment cube":"Native PC EoR texture";
 desc.Type=cube?RESOURCE_DIM_TEX_CUBE:RESOURCE_DIM_TEX_2D;
 desc.Width=checked.width;desc.Height=checked.height;
 desc.MipLevels=checked.mip_levels;desc.ArraySize=checked.face_count;
 desc.SampleCount=1;desc.Format=format;
 desc.Usage=USAGE_IMMUTABLE;desc.BindFlags=BIND_SHADER_RESOURCE;
 TextureData data{};
 data.pSubResources=subresources.data();
 data.NumSubresources=static_cast<Uint32>(subresources.size());
 NativePcUploadedTexture out;
 out.source_resource_hash=checked.hash;
 out.mip_levels=checked.mip_levels;
 out.view_kind=view_kind;
 out.upload_payload_bytes=checked.bytes.size()-148u;
 host_device->CreateTexture(desc,&data,&out.texture);
 if(format==TEX_FORMAT_R8_UNORM && !out.InitializeReplicatedR8View())
  throw std::runtime_error("Native PC R8 replicated shader view unavailable");
 if(!out.texture || !out.SRV() ||
    out.texture->GetDesc().MipLevels!=out.mip_levels)
  throw std::runtime_error("Vulkan/DiligentCore rejected native PC DDS texture");
 return out;
}
} // namespace hulk::eor::gpu
