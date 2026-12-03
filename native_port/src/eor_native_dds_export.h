#pragma once
// Serialize the same tightly packed original mip bytes used by native Vulkan.
// DDS DX10 stores channel/block layout, not an inferred material color space.
// Source gamma/sign interpretation remains a separate material contract.
#include "eor_xenos_texture_mips.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

namespace hulk::eor::textures {
inline std::vector<std::byte> EncodeNativeDds(
    std::span<const PreparedHostImage> faces) {
  if((faces.size()!=1 && faces.size()!=6) || faces.front().mips.empty())
    throw std::invalid_argument("DDS requires one 2D image or all six cube faces");
  const auto format=faces.front().format;
  // DXGI_FORMAT values from the Windows DDS specification. BGRA follows
  // the verified original 0x06 channel order. R8 must expand to RRRR.
  uint32_t dxgi=0,block=1,bytes=0;
  switch(format) {
    case XenosTextureFormat::BC1:dxgi=71;block=4;bytes=8;break;
    case XenosTextureFormat::BC2:dxgi=74;block=4;bytes=16;break;
    case XenosTextureFormat::BC3:dxgi=77;block=4;bytes=16;break;
    case XenosTextureFormat::BC4:dxgi=80;block=4;bytes=8;break;
    case XenosTextureFormat::BC5:dxgi=83;block=4;bytes=16;break;
    case XenosTextureFormat::RGBA8:dxgi=87;bytes=4;break;
    case XenosTextureFormat::RGBA16F:dxgi=10;bytes=8;break;
    case XenosTextureFormat::R8:dxgi=28;bytes=1;break;
    default:throw std::invalid_argument("Unsupported DDS source format");
  }
  const auto& base=faces.front().mips.front();
  const auto levels=faces.front().mips.size();
  if(!base.width || !base.height || base.width>8192 || base.height>8192 ||
     levels>14 || (faces.size()==6 && base.width!=base.height))
    throw std::invalid_argument("DDS source dimensions invalid");
  const uint32_t expand=format==XenosTextureFormat::R8?4u:1u;
  uint64_t payload=0;
  for(const auto& face:faces) {
    if(face.format!=format || face.mips.size()!=levels)
      throw std::invalid_argument("DDS cube faces have different format or mip count");
    uint32_t w=base.width,h=base.height;
    for(size_t i=0;i<levels;++i) {
      const auto& m=face.mips[i];
      const uint64_t pitch=uint64_t((w+block-1)/block)*bytes;
      const uint64_t size=pitch*((h+block-1)/block);
      if(m.width!=w || m.height!=h || m.row_pitch_bytes!=pitch ||
         m.blocks.size()!=size || (w==1 && h==1 && i+1!=levels))
        throw std::invalid_argument("DDS source mip layout invalid");
      payload+=size*expand;
      if(payload>(512ull<<20))
        throw std::invalid_argument("DDS output exceeds offline memory budget");
      w=std::max(1u,w/2);h=std::max(1u,h/2);
    }
  }
  std::vector<std::byte> out(148);
  out.reserve(148+static_cast<size_t>(payload));
  const auto set=[&](size_t at,uint32_t value) {
    for(unsigned i=0;i<4;++i)out[at+i]=std::byte((value>>(8*i))&255u);
  };
  const bool cube=faces.size()==6,mipped=levels>1;
  set(0,0x20534444u);set(4,124); // DDS magic and DDS_HEADER size
  set(8,0x1007u|(block==4?0x80000u:0x8u)|(mipped?0x20000u:0u));
  set(12,base.height);set(16,base.width);
  set(20,block==4?static_cast<uint32_t>(base.blocks.size()):base.row_pitch_bytes*expand);
  set(28,static_cast<uint32_t>(levels));
  set(76,32);set(80,4);set(84,0x30315844u); // FourCC DX10
  set(108,0x1000u|((cube||mipped)?8u:0u)|(mipped?0x400000u:0u));
  set(112,cube?0xfe00u:0u); // all six faces, never partial
  set(128,dxgi);set(132,3);set(136,cube?4u:0u);set(140,1);
  // DDS stores face-major, then largest-to-smallest mip order.
  for(const auto& face:faces)for(const auto& mip:face.mips) {
    if(expand==1)out.insert(out.end(),mip.blocks.begin(),mip.blocks.end());
    else for(const auto b:mip.blocks)out.insert(out.end(),4,b);
  }
  return out;
}
} // namespace hulk::eor::textures
