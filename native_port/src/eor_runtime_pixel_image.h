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
#include <type_traits>
namespace hulk::eor::xdk {
struct RuntimePixelMip {
  uint32_t width=0,height=0,row_pitch=0;
  std::vector<std::byte> pixels; // tightly packed native byte/block order
};
struct RuntimePixelImage {
  uint32_t guest_object=0,format=0,width=0,height=0,row_pitch=0;
  std::array<uint32_t,6> fetch{};
  std::vector<std::byte> pixels; // base mip, tightly packed native byte/block order
  std::vector<RuntimePixelMip> lower_mips; // original levels 1..max, no synthesized levels
};
struct RuntimePixelLayout {
  uint32_t format=0,width=0,height=0,block=0,bpb=0,pitch=0,address=0,endian_xor=0;
  uint32_t origin_x=0,origin_y=0; // storage blocks
  uint32_t storage_height=0,mip_max_level=0,mip_address=0;
  bool tiled=false,packed_mips=false;
};
inline std::optional<RuntimePixelLayout> DecodeRuntimePixelLayout(
    const std::array<uint32_t,6>& f) noexcept {
  const auto signs=f[0]&1023u;
  // Native live capture currently supports a 2D/2D-or-stacked descriptor
  // only, with base level 0. A non-zero mip address is distinct from the
  // base allocation and is decoded below; it is never folded into the base.
  const auto mip_min=(f[4]>>2)&15u;
  const auto declared_mip_max=(f[4]>>6)&15u;
  const uint32_t mip_address=(f[5]>>12)<<12;
  if((signs!=2u && signs!=254u) || (f[1]&(1u<<10)) ||
     ((f[5]>>9)&3u)!=1u || (f[2]>>26) || mip_min!=0u)return {};
  RuntimePixelLayout p;
  p.format=f[1]&63u;p.width=(f[2]&8191u)+1u;p.height=((f[2]>>13)&8191u)+1u;
  const auto sample=f[3]&0x7ffffu;
  switch(p.format) {
    case 2: if(sample!=0xd10u)p.block=0;else {p.block=1;p.bpb=1;}break;
    case 6: if(sample!=0xc14u && sample!=0xd10u && sample!=0x1414u)p.block=0;
            else {p.block=1;p.bpb=4;}break;
    case 18: if(sample!=0xd10u)p.block=0;else {p.block=4;p.bpb=8;}break;
    case 19: case 20: if(sample!=0xd10u)p.block=0;else {p.block=4;p.bpb=16;}break;
    case 29: if(sample!=0xd11u || signs!=2u)p.block=0;else {p.block=1;p.bpb=8;}break;
    default:return {};
  }
  if(!p.block || !p.bpb)return {};
  p.tiled=(f[0]>>31)!=0;
  p.packed_mips=(f[5]&(1u<<11))!=0;
  const uint32_t texel_pitch=((f[0]>>22)&511u)*32u;
  const uint32_t blocks=(texel_pitch+p.block-1u)/p.block;
  // The base fetch pitch is authoritative. Xenos requires 32-block tile
  // alignment for tiled storage; the live linear subset has an already
  // byte-aligned source pitch (retain 32-block rounding used by the base
  // capture path so a malformed short pitch cannot expose adjacent rows).
  p.pitch=(blocks+31u)&~31u;
  p.address=(f[1]>>12)<<12;
  p.mip_address=mip_address;
  constexpr uint32_t lanes[]{0,1,3,2};
  p.endian_xor=lanes[(f[1]>>6)&3u];
  p.storage_height=((p.height+p.block-1u)/p.block+31u)&~31u;
  if(mip_address && declared_mip_max) p.mip_max_level=declared_mip_max;
  // Xenos clamps an advertised mip range to the base level when mip_address
  // is zero. Do not manufacture levels from stale MAX_MIP_LEVEL bits.
  const uint32_t max_dimension=std::max(p.width,p.height);
  const uint32_t max_valid_mip=std::bit_width(max_dimension)-1u;
  if(!p.address || p.address>=0x20000000u || !texel_pitch ||
     p.width>4096u || p.height>4096u || p.pitch>8192u ||
     uint64_t(p.width+p.block-1u)/p.block>p.pitch ||
     uint64_t(p.height+p.block-1u)/p.block>8192u ||
     p.mip_max_level>max_valid_mip ||
     (p.mip_max_level && (!p.mip_address || p.mip_address>=0x20000000u)) ||
     (p.mip_max_level && ((p.width&(p.width-1u)) || (p.height&(p.height-1u)))) ||
     (p.mip_max_level && p.packed_mips && !p.tiled))return {};
  if(p.packed_mips && std::min(p.width,p.height)<=16u) {
    const auto log_w=std::bit_width(p.width-1u),log_h=std::bit_width(p.height-1u);
    if(log_w>log_h)p.origin_y=16u/p.block;
    else p.origin_x=16u/p.block;
  }
  if(uint64_t(p.origin_x)+(p.width+p.block-1u)/p.block>p.pitch ||
     uint64_t(p.origin_y)+(p.height+p.block-1u)/p.block>8192u)return {};
  return p;
}
inline bool MatchesRuntimePixelImage(const RuntimePixelImage& image,uint32_t owner,
    const std::array<uint32_t,6>& fetch) noexcept {
  if(!owner || image.guest_object!=owner || image.fetch!=fetch)return false;
  const auto p=DecodeRuntimePixelLayout(fetch);
  if(!p || p->format!=image.format || p->width!=image.width || p->height!=image.height)return false;
  const auto blocks_x=(p->width+p->block-1u)/p->block;
  const auto blocks_y=(p->height+p->block-1u)/p->block;
  const uint64_t row=uint64_t(blocks_x)*p->bpb;
  if(row!=image.row_pitch || row*blocks_y!=image.pixels.size() ||
     image.lower_mips.size()!=p->mip_max_level)return false;
  for(uint32_t level=1;level<=p->mip_max_level;++level) {
    const auto& mip=image.lower_mips[level-1u];
    const uint32_t width=std::max(1u,p->width>>level);
    const uint32_t height=std::max(1u,p->height>>level);
    const uint64_t mip_row=uint64_t((width+p->block-1u)/p->block)*p->bpb;
    const uint64_t bytes=mip_row*((height+p->block-1u)/p->block);
    if(mip.width!=width || mip.height!=height || mip.row_pitch!=mip_row ||
       mip.pixels.size()!=bytes)return false;
  }
  return true;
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
inline uint64_t RuntimePixelLevelEnd(const RuntimePixelLayout& p) {
  const uint32_t width=(p.width+p.block-1u)/p.block;
  const uint32_t height=(p.height+p.block-1u)/p.block;
  if(!width || !height || !p.pitch)return 0;
  const auto offset=[&](uint32_t x,uint32_t y)->uint64_t {
    const uint32_t sx=x+p.origin_x,sy=y+p.origin_y;
    return p.tiled?textures::OriginalTiled2DOffset(sx,sy,p.pitch,p.bpb):
        (uint64_t(sy)*p.pitch+sx)*p.bpb;
  };
  uint64_t end=p.tiled?RuntimePixelTiledEnd(p):offset(width-1u,height-1u)+p.bpb;
  if(p.endian_xor)end=(end+3u)&~uint64_t(3u);
  return end;
}
inline uint32_t RuntimeRoundUp(uint32_t value,uint32_t alignment) noexcept {
  return (value+alignment-1u)&~(alignment-1u);
}
inline bool RuntimePackedMipOrigin(uint32_t width,uint32_t height,uint32_t block,
    uint32_t tile,uint32_t& x,uint32_t& y) noexcept {
  if(!width || !height || !block || tile>14u)return false;
  const uint32_t log_w=std::bit_width(width-1u);
  const uint32_t log_h=std::bit_width(height-1u);
  if(std::min(log_w,log_h)>4u)return false;
  uint32_t px=0,py=0;
  if(tile<3u) {
    if(log_w>log_h)py=16u>>tile;
    else px=16u>>tile;
  } else {
    if(log_w>log_h)px=16u>>(tile-2u);
    else py=16u>>(tile-2u);
  }
  x=px/block;y=py/block;
  return true;
}
struct RuntimePixelMipPlan {
  std::vector<RuntimePixelLayout> layouts; // base at 0, then original LOD 1..N
  std::vector<uint64_t> mip_offsets;       // lower-level offsets from mip_address
  uint64_t lower_source_bytes=0;
};
inline std::optional<RuntimePixelMipPlan> BuildRuntimePixelMipPlan(
    const RuntimePixelLayout& base) {
  RuntimePixelMipPlan plan;
  plan.layouts.reserve(size_t(base.mip_max_level)+1u);
  plan.mip_offsets.resize(size_t(base.mip_max_level)+1u);
  plan.layouts.push_back(base);
  if(!base.mip_max_level)return plan;
  uint32_t packed_start=base.mip_max_level+1u;
  if(base.packed_mips) {
    for(uint32_t level=1;level<=base.mip_max_level;++level) {
      const auto width=std::max(1u,base.width>>level);
      const auto height=std::max(1u,base.height>>level);
      if(std::min(width,height)<=16u) {packed_start=level;break;}
    }
  }
  const bool has_packed_tail=base.packed_mips &&
      packed_start<=base.mip_max_level;
  uint64_t cursor=0,packed_end=0;
  for(uint32_t level=1;level<=base.mip_max_level;++level) {
    RuntimePixelLayout mip{};
    mip.format=base.format;mip.block=base.block;mip.bpb=base.bpb;
    mip.width=std::max(1u,base.width>>level);
    mip.height=std::max(1u,base.height>>level);
    mip.endian_xor=base.endian_xor;mip.tiled=base.tiled;
    const uint32_t blocks_x=(mip.width+mip.block-1u)/mip.block;
    const uint32_t blocks_y=(mip.height+mip.block-1u)/mip.block;
    mip.storage_height=RuntimeRoundUp(blocks_y,32u);
    const bool packed_level=has_packed_tail && level>=packed_start;
    if(packed_level) {
      mip.pitch=32u;mip.storage_height=32u;
      if(!RuntimePackedMipOrigin(mip.width,mip.height,mip.block,
            level-packed_start,mip.origin_x,mip.origin_y))return {};
      plan.mip_offsets[level]=cursor;
      const auto end=RuntimePixelLevelEnd(mip);
      if(!end || end>(16u<<20))return {};
      packed_end=std::max(packed_end,end);
    } else {
      if(mip.tiled) mip.pitch=RuntimeRoundUp(blocks_x,32u);
      else {
        const uint64_t row_bytes=uint64_t(RuntimeRoundUp(blocks_x,32u))*mip.bpb;
        const uint64_t aligned=(row_bytes+255u)&~uint64_t(255u);
        if(!aligned || aligned/mip.bpb>8192u)return {};
        mip.pitch=static_cast<uint32_t>(aligned/mip.bpb);
      }
      plan.mip_offsets[level]=cursor;
      const uint64_t allocation=uint64_t(mip.pitch)*mip.storage_height*mip.bpb;
      if(!allocation || allocation>(16u<<20) ||
         cursor>UINT64_MAX-allocation)return {};
      // Each non-tail level preceding another level occupies its complete
      // Xenos padded allocation. The packed tail shares one final tile.
      if((has_packed_tail && level<packed_start) ||
         (!has_packed_tail && level<base.mip_max_level))cursor+=allocation;
      else if(!has_packed_tail) {
        const auto end=RuntimePixelLevelEnd(mip);
        if(!end || cursor>UINT64_MAX-end)return {};
        plan.lower_source_bytes=cursor+end;
      }
    }
    plan.layouts.push_back(mip);
  }
  if(has_packed_tail) {
    if(!packed_end || cursor>UINT64_MAX-packed_end)return {};
    plan.lower_source_bytes=cursor+packed_end;
  }
  if(!plan.lower_source_bytes || plan.lower_source_bytes>(16u<<20))return {};
  return plan;
}
inline std::optional<RuntimePixelMip> DecodeRuntimePixelLevel(
    const RuntimePixelLayout& layout,std::span<const std::byte> source) {
  const uint32_t width=(layout.width+layout.block-1u)/layout.block;
  const uint32_t height=(layout.height+layout.block-1u)/layout.block;
  const uint64_t row=uint64_t(width)*layout.bpb;
  const uint64_t bytes=row*height;
  const uint64_t end=RuntimePixelLevelEnd(layout);
  if(!width || !height || !row || !bytes || bytes>(16u<<20) || end>source.size())return {};
  RuntimePixelMip image;
  image.width=layout.width;image.height=layout.height;
  image.row_pitch=static_cast<uint32_t>(row);
  image.pixels.resize(static_cast<size_t>(bytes));
  const auto offset=[&](uint32_t x,uint32_t y)->uint64_t {
    const uint32_t sx=x+layout.origin_x,sy=y+layout.origin_y;
    return layout.tiled?textures::OriginalTiled2DOffset(
        sx,sy,layout.pitch,layout.bpb):
        (uint64_t(sy)*layout.pitch+sx)*layout.bpb;
  };
  if(!layout.tiled && (offset(0,0)&3u)==0u &&
     (uint64_t(layout.pitch)*layout.bpb&3u)==0u) {
    const auto rows=[&]<uint32_t Lane>() {
      for(uint32_t y=0;y<height;++y)
        CopyRuntimeLinearRow<Lane>(
            source.data()+static_cast<size_t>(offset(0,y)),
            image.pixels.data()+size_t(y)*image.row_pitch,image.row_pitch);
    };
    switch(layout.endian_xor) {
      case 0u:rows.template operator()<0u>();break;
      case 1u:rows.template operator()<1u>();break;
      case 2u:rows.template operator()<2u>();break;
      case 3u:rows.template operator()<3u>();break;
      default:return {};
    }
    return image;
  }
  for(uint32_t y=0;y<height;++y)for(uint32_t x=0;x<width;++x) {
    const auto from=offset(x,y),to=(uint64_t(y)*width+x)*layout.bpb;
    if(from+layout.bpb>end)return {};
    if(!layout.endian_xor) {
      std::copy_n(source.data()+static_cast<size_t>(from),layout.bpb,
                  image.pixels.data()+static_cast<size_t>(to));
      continue;
    }
    for(uint32_t b=0;b<layout.bpb;++b) {
      const auto lane=(from+b)^layout.endian_xor;
      if(lane>=end)return {};
      image.pixels[static_cast<size_t>(to+b)]=source[static_cast<size_t>(lane)];
    }
  }
  return image;
}
enum class RuntimePixelCaptureFailure : uint8_t {
  None, InvalidInput, UnsupportedFetch, InvalidMipPlan, InvalidBaseLayout,
  ImageBudgetExceeded, PhysicalRangeInvalid, BaseReadFailed, MipReadFailed,
  BaseDecodeFailed, MipRangeInvalid, MipDecodeFailed
};
inline const char* RuntimePixelCaptureFailureName(RuntimePixelCaptureFailure reason) noexcept {
  switch(reason) {
    case RuntimePixelCaptureFailure::None:return "none";
    case RuntimePixelCaptureFailure::InvalidInput:return "invalid-input";
    case RuntimePixelCaptureFailure::UnsupportedFetch:return "unsupported-fetch";
    case RuntimePixelCaptureFailure::InvalidMipPlan:return "invalid-mip-plan";
    case RuntimePixelCaptureFailure::InvalidBaseLayout:return "invalid-base-layout";
    case RuntimePixelCaptureFailure::ImageBudgetExceeded:return "image-budget-exceeded";
    case RuntimePixelCaptureFailure::PhysicalRangeInvalid:return "physical-range-invalid";
    case RuntimePixelCaptureFailure::BaseReadFailed:return "base-read-failed";
    case RuntimePixelCaptureFailure::MipReadFailed:return "mip-read-failed";
    case RuntimePixelCaptureFailure::BaseDecodeFailed:return "base-decode-failed";
    case RuntimePixelCaptureFailure::MipRangeInvalid:return "mip-range-invalid";
    case RuntimePixelCaptureFailure::MipDecodeFailed:return "mip-decode-failed";
  }
  return "unknown";
}
template<class ReadPhysical>
std::shared_ptr<const RuntimePixelImage> CaptureRuntimePixelImage(
    uint32_t owner,const std::array<uint32_t,6>& fetch,ReadPhysical read,size_t budget,
    RuntimePixelDecodeCache* decoded=nullptr,
    RuntimePixelCaptureFailure* failure=nullptr) {
  if(failure)*failure=RuntimePixelCaptureFailure::None;
  const auto reject=[&](RuntimePixelCaptureFailure why) {
    if(failure)*failure=why;
    return std::shared_ptr<const RuntimePixelImage>{};
  };
  if(!owner)return reject(RuntimePixelCaptureFailure::InvalidInput);
  // Raw function pointers are the only nullable callback form used here.
  // Lambdas (capturing or not) remain valid callable objects and must not
  // be tested via a bool conversion to avoid -Waddress on noncapturing ones.
  if constexpr (std::is_pointer_v<ReadPhysical>) {
    if(read==nullptr)return reject(RuntimePixelCaptureFailure::InvalidInput);
  }
  const auto base=DecodeRuntimePixelLayout(fetch);
  if(!base)return reject(RuntimePixelCaptureFailure::UnsupportedFetch);
  std::optional<RuntimePixelMipPlan> plan;
  try {plan=BuildRuntimePixelMipPlan(*base);}
  catch(...) {return reject(RuntimePixelCaptureFailure::InvalidMipPlan);}
  if(!plan)return reject(RuntimePixelCaptureFailure::InvalidMipPlan);
  uint64_t base_end=0;
  try {base_end=RuntimePixelLevelEnd(*base);}
  catch(...) {return reject(RuntimePixelCaptureFailure::InvalidBaseLayout);}
  const uint64_t total=base_end+plan->lower_source_bytes;
  constexpr uint64_t max_image=16u<<20;
  if(!base_end)return reject(RuntimePixelCaptureFailure::InvalidBaseLayout);
  if(total>max_image || total>budget)
    return reject(RuntimePixelCaptureFailure::ImageBudgetExceeded);
  if(uint64_t(base->address)+base_end>0x20000000ull ||
     (plan->lower_source_bytes &&
       uint64_t(base->mip_address)+plan->lower_source_bytes>0x20000000ull))
    return reject(RuntimePixelCaptureFailure::PhysicalRangeInvalid);
  std::vector<std::byte> base_source(static_cast<size_t>(base_end));
  if(!read(base->address,base_source.data(),base_source.size()))
    return reject(RuntimePixelCaptureFailure::BaseReadFailed);
  std::vector<std::byte> mip_source;
  if(plan->lower_source_bytes) {
    mip_source.resize(static_cast<size_t>(plan->lower_source_bytes));
    if(!read(base->mip_address,mip_source.data(),mip_source.size()))
      return reject(RuntimePixelCaptureFailure::MipReadFailed);
  }
  std::vector<std::byte> raw;
  raw.reserve(static_cast<size_t>(total));
  raw.insert(raw.end(),base_source.begin(),base_source.end());
  raw.insert(raw.end(),mip_source.begin(),mip_source.end());
  if(decoded)if(auto known=decoded->Find(owner,fetch,raw))return known;
  std::optional<RuntimePixelMip> first;
  try {first=DecodeRuntimePixelLevel(*base,base_source);}
  catch(...) {return reject(RuntimePixelCaptureFailure::BaseDecodeFailed);}
  if(!first)return reject(RuntimePixelCaptureFailure::BaseDecodeFailed);
  auto image=std::make_shared<RuntimePixelImage>();
  image->guest_object=owner;image->format=base->format;
  image->width=base->width;image->height=base->height;
  image->row_pitch=first->row_pitch;image->pixels=first->pixels;image->fetch=fetch;
  image->lower_mips.reserve(base->mip_max_level);
  for(uint32_t level=1;level<=base->mip_max_level;++level) {
    const auto& layout=plan->layouts[level];
    const auto offset=plan->mip_offsets[level];
    uint64_t end=0;
    try {end=RuntimePixelLevelEnd(layout);}
    catch(...) {return reject(RuntimePixelCaptureFailure::MipRangeInvalid);}
    if(offset>mip_source.size() || end>mip_source.size()-offset)
      return reject(RuntimePixelCaptureFailure::MipRangeInvalid);
    std::optional<RuntimePixelMip> decoded_level;
    try {
      decoded_level=DecodeRuntimePixelLevel(
          layout,std::span<const std::byte>(mip_source).subspan(
              static_cast<size_t>(offset),static_cast<size_t>(end)));
    } catch(...) {return reject(RuntimePixelCaptureFailure::MipDecodeFailed);}
    if(!decoded_level)return reject(RuntimePixelCaptureFailure::MipDecodeFailed);
    image->lower_mips.push_back(*decoded_level);
  }
  if(decoded)decoded->Remember(std::move(raw),image);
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
    const auto same_pixels=[&](const RuntimePixelImage& a,const RuntimePixelImage& b) {
      if(a.pixels!=b.pixels || a.lower_mips.size()!=b.lower_mips.size())return false;
      for(size_t i=0;i<a.lower_mips.size();++i)
        if(a.lower_mips[i].pixels!=b.lower_mips[i].pixels)return false;
      return true;
    };
    if(old!=latest_.end() && (old->second==image || same_pixels(*old->second,*image)))return old->second;
    uint64_t bytes=image->pixels.size();
    for(const auto& mip:image->lower_mips)bytes+=mip.pixels.size();
    if(bytes>budget_-used_ || (old==latest_.end() && latest_.size()>=1024u))return {};
    latest_.insert_or_assign(key,image);
    used_+=static_cast<size_t>(bytes);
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
