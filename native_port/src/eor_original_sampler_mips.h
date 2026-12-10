#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <optional>

namespace hulk::eor::gpu {
struct OriginalMipWindow {
  uint32_t base=0,count=0;
};
// Find the exact guest-visible base in an independently verified complete
// original archive mip chain. Vulkan's SRV makes relative LOD zero refer
// to that level; never silently substitute the largest texture level.
inline std::optional<OriginalMipWindow> PlanOriginalMipWindow(
    uint32_t width,uint32_t height,uint32_t levels,
    uint32_t guest_width,uint32_t guest_height) noexcept {
  if(!width || !height || !guest_width || !guest_height ||
     !levels || levels>static_cast<uint32_t>(std::bit_width(std::max(width,height))))return {};
  for(uint32_t i=0;i<levels;++i)
    if(std::max(1u,width>>i)==guest_width &&
       std::max(1u,height>>i)==guest_height)
      return OriginalMipWindow{i,levels-i};
  return {};
}
// Xenos min/max fields are relative to the bound image's base, not the
// original full archive dimensions. No missing level may be synthesized.
struct OriginalSamplerMipRange {uint32_t lo=0,hi=0;};
inline std::optional<OriginalSamplerMipRange> PlanOriginalSamplerMipRange(
    uint32_t width,uint32_t height,uint32_t available_levels,
    bool base_resident,bool mip_resident,uint32_t lo,uint32_t hi,
    bool mip_disabled) noexcept {
  if(!width || !height || !available_levels || lo>15 || hi>15 ||
     available_levels>static_cast<uint32_t>(std::bit_width(std::max(width,height))))return {};
  const auto last=static_cast<uint32_t>(std::bit_width(std::max(width,height)))-1u;
  if(mip_resident) {
    lo=std::min(lo,last);hi=std::max(lo,std::min(hi,last));
  } else lo=hi=0;
  if(!base_resident) {
    if(!hi)return {};
    lo=std::max(lo,1u);
  }
  if(mip_disabled)hi=lo;
  if(hi>=available_levels)return {};
  return OriginalSamplerMipRange{lo,hi};
}
struct NativeWorldMipBinding {OriginalMipWindow window;OriginalSamplerMipRange range;};
// With implicit normalized derivatives and an exact uniform power-of-two
// scale, opening the original full SRV shifts computed LOD by base.
// Preserve the same physical far mip clamp; only reveal finer source mips.
inline NativeWorldMipBinding PlanNativeWorldMipBinding(
    uint32_t width,uint32_t height,uint32_t guest_width,uint32_t guest_height,
    OriginalMipWindow window,OriginalSamplerMipRange range,bool eligible) noexcept {
  const NativeWorldMipBinding original{window,range};
  // NPOT extents are equally valid if both axes have the exact same
  // scale; the checked shifts below reject rounding or a saturated axis.
  if(!eligible || !width || !height || !guest_width || !guest_height ||
     !window.base || window.base>=16u || window.count<=1u ||
     window.count>32u-window.base || range.lo || !range.hi || range.hi>=window.count ||
     (uint64_t(guest_width)<<window.base)!=width ||
     (uint64_t(guest_height)<<window.base)!=height ||
     window.base+window.count>static_cast<uint32_t>(std::bit_width(std::max(width,height))))return original;
  return {{0u,window.base+window.count},{0u,window.base+range.hi}};
}
// Use the same source fetch fields in the live binder and offline preflight.
// A reflected 1D image backed by an authenticated 2D row still has height 1.
inline std::optional<OriginalSamplerMipRange> PlanOriginalScalarFetchMipRange(
    const std::array<uint32_t,6>& fetch,uint32_t width,uint32_t height,
    uint32_t available_levels,bool force_point) noexcept {
  const auto mip=force_point?0u:(fetch[3]>>23&3u);
  if(mip>2u)return {};
  return PlanOriginalSamplerMipRange(width,height,available_levels,
      (fetch[1]>>12&0x1ffffu)!=0,(fetch[5]>>12&0x1ffffu)!=0,
      fetch[4]>>2&15u,fetch[4]>>6&15u,mip==2u);
}
} // namespace hulk::eor::gpu
