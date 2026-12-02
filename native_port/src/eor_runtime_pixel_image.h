#pragma once
// Capture the actual bytes of a CPU-produced, single-level original
// 2D XDK texture that has no archive hash (e.g. a frontend image).
// No synthetic texture, guessed archive identity, or emulated GPU view.
// Source fetch layout follows the pinned original hardware descriptor.
#include "eor_xenos_texture_mips.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <map>
#include <utility>
#include <optional>
#include <vector>
namespace hulk::eor::xdk {
struct RuntimePixelImage {
  uint32_t guest_object=0,format=0,width=0,height=0,row_pitch=0;
  std::array<uint32_t,6> fetch{};
  std::vector<std::byte> pixels; // tightly packed native byte/block order
};
struct RuntimePixelLayout {
  uint32_t format=0,width=0,height=0,block=0,bpb=0,pitch=0,address=0,endian_xor=0;
  bool tiled=false;
};
inline std::optional<RuntimePixelLayout> DecodeRuntimePixelLayout(
    const std::array<uint32_t,6>& f) noexcept {
  const auto signs=f[0]&1023u;
  // No arrays, volumes, or sampled non-base mip levels. A zero mip
  // address means only the base exists, even if max LOD is set.
  if((signs!=2u && signs!=254u) || (f[1]&(1u<<10)) ||
     ((f[5]>>9)&3u)!=1u || (f[2]>>26) ||
     ((f[4]>>2)&15u) || (((f[5]>>12)&0x1ffffu) && ((f[4]>>6)&15u)))return {};
  RuntimePixelLayout p;
  p.format=f[1]&63u;p.width=(f[2]&8191u)+1u;p.height=((f[2]>>13)&8191u)+1u;
  // The packed-levels flag does NOT mean level zero is packed.
  // GetPackedMipLevel = max(ceil(log2(min(width,height)))-4,0).
  // Real run #254 rejected a 960x720 tiled BC1 RGB-gamma image with
  // word5=0xa00 and no mip address. Its tail would begin at level 6,
  // so the source base has ordinary tiling. Reject only an actual
  // packed base (<=16 on the shorter axis), whose origin needs decoding.
  if((f[5]&(1u<<11)) && std::min(p.width,p.height)<=16u)return {};
  const auto sample=f[3]&0x7ffffu;
  switch(p.format) {
    case 2: if(sample!=0xd10u)return {};p.block=1;p.bpb=1;break;
    case 6: if(sample!=0xc14u && sample!=0xd10u)return {};p.block=1;p.bpb=4;break;
    case 18: if(sample!=0xd10u)return {};p.block=4;p.bpb=8;break;
    case 19: case 20: if(sample!=0xd10u)return {};p.block=4;p.bpb=16;break;
    case 29: if(sample!=0xd11u || signs!=2u)return {};p.block=1;p.bpb=8;break;
    default:return {};
  }
  const uint32_t texel_pitch=((f[0]>>22)&511u)*32u;
  const uint32_t blocks=(texel_pitch+p.block-1u)/p.block;
  // The base pitch is guest-provided and tile aligned. Do not round
  // linear base rows a second time; only non-base mips use 256-byte pitch.
  p.pitch=(blocks+31u)&~31u;
  p.tiled=(f[0]>>31)!=0;
  p.address=((f[1]>>12)&0x1ffffu)<<12;
  constexpr uint32_t lanes[]{0,1,3,2};
  p.endian_xor=lanes[(f[1]>>6)&3u];
  if(!p.address || !texel_pitch || p.width>4096u || p.height>4096u ||
     p.pitch>8192u || (p.width+p.block-1u)/p.block>p.pitch)return {};
  return p;
}
inline bool MatchesRuntimePixelImage(const RuntimePixelImage& image,uint32_t owner,
    const std::array<uint32_t,6>& fetch) noexcept {
  if(!owner || image.guest_object!=owner || image.fetch!=fetch)return false;
  const auto p=DecodeRuntimePixelLayout(fetch);
  if(!p || p->format!=image.format || p->width!=image.width || p->height!=image.height)return false;
  const uint64_t row=uint64_t((p->width+p->block-1u)/p->block)*p->bpb;
  return row==image.row_pitch &&
      row*((p->height+p->block-1u)/p->block)==image.pixels.size();
}
template<class ReadPhysical>
std::shared_ptr<const RuntimePixelImage> CaptureRuntimePixelImage(
    uint32_t owner,const std::array<uint32_t,6>& fetch,ReadPhysical read,size_t budget) {
  const auto p=DecodeRuntimePixelLayout(fetch);
  if(!owner || !p)return {};
  const auto w=(p->width+p->block-1u)/p->block,h=(p->height+p->block-1u)/p->block;
  const uint64_t size=uint64_t(w)*h*p->bpb;
  constexpr uint64_t max_image=16u<<20;
  if(!size || size>max_image || size>budget)return {};
  const auto offset=[&](uint32_t x,uint32_t y) {
    return p->tiled?textures::OriginalTiled2DOffset(x,y,p->pitch,p->bpb):
        (uint64_t(y)*p->pitch+x)*p->bpb;
  };
  uint64_t end=0;
  if(p->tiled) {
    for(uint32_t y=0;y<h;++y)for(uint32_t x=0;x<w;++x)
      end=std::max(end,offset(x,y)+p->bpb);
  } else end=offset(w-1u,h-1u)+p->bpb;
  // Read only actual touched byte lanes, never the rounded-up storage
  // height, whose padding may extend into an uncommitted physical page.
  if(p->endian_xor)end=(end+3u)&~uint64_t(3u);
  if(!end || end>max_image || end>budget || uint64_t(p->address)+end>0x20000000ull)return {};
  std::vector<std::byte> source(static_cast<size_t>(end));
  if(!read(p->address,source.data(),source.size()))return {};
  auto image=std::make_shared<RuntimePixelImage>();
  image->guest_object=owner;image->format=p->format;image->width=p->width;image->height=p->height;
  image->row_pitch=w*p->bpb;image->fetch=fetch;image->pixels.resize(static_cast<size_t>(size));
  for(uint32_t y=0;y<h;++y)for(uint32_t x=0;x<w;++x) {
    const auto from=offset(x,y),to=(uint64_t(y)*w+x)*p->bpb;
    for(uint32_t b=0;b<p->bpb;++b) {
      const auto lane=(from+b)^p->endian_xor;
      if(lane>=source.size())return {};
      image->pixels[static_cast<size_t>(to+b)]=source[static_cast<size_t>(lane)];
    }
  }
  return image;
}
// Repeated draws may sample the same runtime allocation. Keep only the
// latest immutable snapshot per exact owner/fetch, while each accepted
// Draw retains its own generation. Compare all pixels before sharing:
// unchanged addresses and descriptors alone cannot prove unchanged art.
class RuntimePixelFrameCache {
 public:
  explicit RuntimePixelFrameCache(size_t budget=32u<<20):budget_(budget){}
  void Begin(uint64_t frame) noexcept {
    if(frame==frame_)return;
    latest_.clear();used_=0;frame_=frame;
  }
  std::shared_ptr<const RuntimePixelImage> Adopt(
      std::shared_ptr<const RuntimePixelImage> image) {
    if(!image || !MatchesRuntimePixelImage(*image,image->guest_object,image->fetch))
      return {};
    const Key key{image->guest_object,image->fetch};
    const auto old=latest_.find(key);
    if(old!=latest_.end() && old->second->pixels==image->pixels)return old->second;
    if(image->pixels.size()>budget_-used_ ||
       (old==latest_.end() && latest_.size()>=1024u))return {};
    latest_.insert_or_assign(key,image);
    used_+=image->pixels.size();
    return image;
  }
  size_t ChargedBytes() const noexcept{return used_;}
 private:
  using Key=std::pair<uint32_t,std::array<uint32_t,6>>;
  uint64_t frame_=0;
  size_t budget_,used_=0;
  std::map<Key,std::shared_ptr<const RuntimePixelImage>> latest_;
};
}
