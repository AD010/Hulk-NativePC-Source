#pragma once
#include "eor_endian_row.h"
// Capture the actual bytes of a CPU-produced, single-level original
// 2D XDK texture that has no archive hash (e.g. a frontend image).
// No synthetic texture, guessed archive identity, or emulated GPU view.
// Source fetch layout follows the pinned original hardware descriptor.
#include "eor_xenos_texture_mips.h"
#include "eor_runtime_pixel_view.h"
#include <algorithm>
#include <array>
#include <bit>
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
  uint32_t origin_x=0,origin_y=0; // storage blocks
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
  // A packed-level flag changes the base origin only if the shortest
  // axis is <=16. Real run #254 has a 960x720 nonpacked base despite
  // this flag. For a packed base, the source hardware layout's first
  // mip starts 16 texels along the shorter rounded-power-of-two axis.
  const auto sample=f[3]&0x7ffffu;
  switch(p.format) {
    case 2: if(sample!=0xd10u)return {};p.block=1;p.bpb=1;break;
    case 6: if(sample!=0xc14u && sample!=0xd10u && sample!=0x1414u)return {};p.block=1;p.bpb=4;break;
    case 18: if(sample!=0xd10u)return {};p.block=4;p.bpb=8;break;
    case 19: case 20: if(sample!=0xd10u)return {};p.block=4;p.bpb=16;break;
    case 29: if(sample!=0xd11u || signs!=2u)return {};p.block=1;p.bpb=8;break;
    default:return {};
  }
  if((f[5]&(1u<<11)) && std::min(p.width,p.height)<=16u) {
    const auto log_w=std::bit_width(p.width-1u),log_h=std::bit_width(p.height-1u);
    if(log_w>log_h)p.origin_y=16u/p.block;
    else p.origin_x=16u/p.block;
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
     p.pitch>8192u || uint64_t(p.origin_x)+(p.width+p.block-1u)/p.block>p.pitch ||
     uint64_t(p.origin_y)+(p.height+p.block-1u)/p.block>8192u)return {};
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
// The #256 movie/frontend descriptor uses B,G,R,ONE, not B,G,R,A.
// A constant one is exact in UNORM and remains exact under linear filtering.
// Keep the CPU capture immutable; materialize the swizzle in the host image.
inline bool RuntimePixelOpaqueAlpha(const RuntimePixelImage& image) noexcept {
  return image.format==6u && (image.fetch[3]&0x7ffffu)==0x1414u;
}
inline std::vector<std::byte> PrepareRuntimeOpaqueAlpha(const RuntimePixelImage& image) {
  if(!RuntimePixelOpaqueAlpha(image) ||
     !MatchesRuntimePixelImage(image,image.guest_object,image.fetch))return {};
  auto host=image.pixels;
  for(size_t i=3;i<host.size();i+=4)host[i]=std::byte{255};
  return host;
}
// Linear rows start at a complete endian word. Decode whole words so
// the compiler can vectorize the dynamic frontend/video upload; the last
// partial word may use padded source lanes, never padded destination bytes.
template<uint32_t Lane> inline void CopyRuntimeLinearRow(const std::byte* src,
    std::byte* dst,size_t bytes) noexcept {
  if constexpr(Lane==0u) {
    std::copy_n(src,bytes,dst);
  } else {
    size_t i=0;
    if constexpr(Lane==1u || Lane==3u) {
      // Full endian words only; the final partial word keeps the original
      // padded-source, unpadded-destination semantics.
      i=bytes&~size_t(3u);
      textures::SwapEndianRow<Lane==1u?2u:4u>(dst,src,i);
    } else {
      for(;i+4u<=bytes;i+=4u) {
        dst[i]=src[i+(0u^Lane)];dst[i+1u]=src[i+(1u^Lane)];
        dst[i+2u]=src[i+(2u^Lane)];dst[i+3u]=src[i+(3u^Lane)];
      }
    }
    for(;i<bytes;++i)dst[i]=src[i^Lane];
  }
}
// Exact upper byte bound of the touched blocks, without traversing the
// entire image. In OriginalTiled2DOffset the high address bits are v>>8,
// where v=(macro_index*64+inner)<<log2(bpb), 0<=inner<64.
// Earlier macro groups cannot exceed the last group's high bits.
// R8 shares a group across four macro tiles; 4/8/16-byte blocks use
// only the last macro tile. Evaluate its actual touched coordinates,
// including a partially filled tile and the packed-base origin.
inline uint64_t RuntimePixelTiledEnd(const RuntimePixelLayout& p) {
  const uint32_t w=(p.width+p.block-1u)/p.block,h=(p.height+p.block-1u)/p.block;
  const uint32_t last_x=p.origin_x+w-1u,last_y=p.origin_y+h-1u;
  const uint32_t pitch_tiles=p.pitch/32u;
  const uint32_t last=(last_y/32u)*pitch_tiles+last_x/32u;
  const uint32_t first=p.bpb==1u?(last&~3u):last;
  uint64_t end=0;
  for(uint32_t tile=first;tile<=last;++tile) {
    const uint32_t x=(tile%pitch_tiles)*32u,y=(tile/pitch_tiles)*32u;
    const uint32_t x0=std::max(x,p.origin_x),x1=std::min(x+31u,last_x);
    const uint32_t y0=std::max(y,p.origin_y),y1=std::min(y+31u,last_y);
    if(x0>x1 || y0>y1)continue;
    for(uint32_t sy=y0;sy<=y1;++sy)
      for(uint32_t sx=x0;sx<=x1;++sx)
        end=std::max(end,textures::OriginalTiled2DOffset(sx,sy,p.pitch,p.bpb)+p.bpb);
  }
  return end;
}
// One bounded decoded-image entry. Raw bytes, owner and ALL fetch words
// must match; the cache never substitutes a stale image on failed reads.
// Retain this across Present epochs to avoid decoding unchanged UI art.
class RuntimePixelDecodeCache {
 public:
  std::shared_ptr<const RuntimePixelImage> Find(uint32_t owner,
      const std::array<uint32_t,6>& fetch,const std::vector<std::byte>& raw) const noexcept {
    if(image_ && image_->guest_object==owner && image_->fetch==fetch && raw_==raw)return image_;
    return {};
  }
  void Remember(std::vector<std::byte> raw,std::shared_ptr<const RuntimePixelImage> image) noexcept {
    raw_=std::move(raw);image_=std::move(image);
  }
 private:
  std::vector<std::byte> raw_;
  std::shared_ptr<const RuntimePixelImage> image_;
};
template<class ReadPhysical>
std::shared_ptr<const RuntimePixelImage> CaptureRuntimePixelImage(
    uint32_t owner,const std::array<uint32_t,6>& fetch,ReadPhysical read,size_t budget,
    RuntimePixelDecodeCache* decoded=nullptr) {
  const auto p=DecodeRuntimePixelLayout(fetch);
  if(!owner || !p)return {};
  const auto w=(p->width+p->block-1u)/p->block,h=(p->height+p->block-1u)/p->block;
  const uint64_t size=uint64_t(w)*h*p->bpb;
  constexpr uint64_t max_image=16u<<20;
  if(!size || size>max_image || size>budget)return {};
  const auto offset=[&](uint32_t x,uint32_t y) {
    const uint32_t sx=x+p->origin_x,sy=y+p->origin_y;
    return p->tiled?textures::OriginalTiled2DOffset(sx,sy,p->pitch,p->bpb):
        (uint64_t(sy)*p->pitch+sx)*p->bpb;
  };
  uint64_t end=p->tiled?RuntimePixelTiledEnd(*p):offset(w-1u,h-1u)+p->bpb;
  // Read only actual touched byte lanes, never the rounded-up storage
  // height, whose padding may extend into an uncommitted physical page.
  if(p->endian_xor)end=(end+3u)&~uint64_t(3u);
  if(!end || end>max_image || end>budget || uint64_t(p->address)+end>0x20000000ull)return {};
  std::vector<std::byte> source(static_cast<size_t>(end));
  if(!read(p->address,source.data(),source.size()))return {};
  if(decoded)if(auto known=decoded->Find(owner,fetch,source))return known;
  auto image=std::make_shared<RuntimePixelImage>();
  image->guest_object=owner;image->format=p->format;image->width=p->width;image->height=p->height;
  image->row_pitch=w*p->bpb;image->fetch=fetch;image->pixels.resize(static_cast<size_t>(size));
  if(!p->tiled && (offset(0,0)&3u)==0u &&
     (uint64_t(p->pitch)*p->bpb&3u)==0u) {
    const auto rows=[&]<uint32_t Lane>() {
      for(uint32_t y=0;y<h;++y)
        CopyRuntimeLinearRow<Lane>(
            source.data()+static_cast<size_t>(offset(0,y)),
            image->pixels.data()+size_t(y)*image->row_pitch,image->row_pitch);
    };
    switch(p->endian_xor) {
      case 0u:rows.template operator()<0u>();break;
      case 1u:rows.template operator()<1u>();break;
      case 2u:rows.template operator()<2u>();break;
      case 3u:rows.template operator()<3u>();break;
      default:return {};
    }
    if(decoded)decoded->Remember(std::move(source),image);
    return image;
  }
  for(uint32_t y=0;y<h;++y)for(uint32_t x=0;x<w;++x) {
    const auto from=offset(x,y),to=(uint64_t(y)*w+x)*p->bpb;
    if(!p->endian_xor) {
      if(from+p->bpb>source.size())return {};
      std::copy_n(source.data()+static_cast<size_t>(from),p->bpb,
                  image->pixels.data()+static_cast<size_t>(to));
      continue;
    }
    for(uint32_t b=0;b<p->bpb;++b) {
      const auto lane=(from+b)^p->endian_xor;
      if(lane>=source.size())return {};
      image->pixels[static_cast<size_t>(to+b)]=source[static_cast<size_t>(lane)];
    }
  }
  if(decoded)decoded->Remember(std::move(source),image);
  return image;
}
// Bound physical reads as well as retained images. A repeated texture
// with an unchanged descriptor still needs a fresh byte comparison;
// a failed read must also consume the attempted transfer budget.
class RuntimePixelReadBudget {
 public:
  explicit RuntimePixelReadBudget(size_t bytes=64u<<20,size_t calls=256u)
      :max_bytes_(bytes),max_calls_(calls){}
  void Begin(uint64_t frame) noexcept {
    if(frame==frame_)return;
    frame_=frame;used_bytes_=0;used_calls_=0;
  }
  bool Charge(size_t bytes) noexcept {
    if(!bytes || used_calls_>=max_calls_ || bytes>max_bytes_-used_bytes_)return false;
    used_bytes_+=bytes;++used_calls_;return true;
  }
  size_t Remaining() const noexcept{return max_bytes_-used_bytes_;}
 private:
  uint64_t frame_=0;
  size_t max_bytes_,max_calls_,used_bytes_=0,used_calls_=0;
};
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
    if(old!=latest_.end() && (old->second==image || old->second->pixels==image->pixels))return old->second;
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
