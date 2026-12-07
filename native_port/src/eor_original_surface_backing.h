#pragma once
#include <cstdint>
#include <optional>

namespace hulk::eor::gpu {
// Source-import evidence only. The result is never a native allocation
// address. The old layout can authenticate that two distinct wrappers
// inherit the same original contents before the native graph is built.
struct OriginalSampleRange {
  uint32_t first=0,end=0;
  constexpr bool Disjoint(OriginalSampleRange rhs) const noexcept {
    return end<=rhs.first || rhs.end<=first;
  }
};
inline constexpr std::optional<OriginalSampleRange> Original32BitSampleRange(
    uint32_t pitch,uint32_t height,uint32_t samples,uint32_t base) noexcept {
  if(!pitch || !height || (samples!=1u && samples!=4u) || base>=2048u)return {};
  const uint64_t scale=samples==4u?2u:1u;
  const uint64_t rows=(uint64_t(height)*scale+15u)/16u;
  const uint64_t cols=(uint64_t(pitch)*scale+79u)/80u;
  // Limit before multiplying, including malformed 32-bit inputs.
  if(!rows || !cols || cols>2048u || rows>2048u || rows*cols>2048u-base)return {};
  return OriginalSampleRange{base,base+static_cast<uint32_t>(rows*cols)};
}
// The original 32-bit color/depth surface has a pitch measured in pixels;
// the 4x layout doubles X and Y in the physical sample domain. Only
// identical complete sample rectangles and identical base tiles qualify.
// This is not a guest-memory cache and does not reinterpret formats.
struct OriginalSampleLayout {
  uint32_t width=0,height=0,pitch=0,samples=0,base_tile=0;
};
inline constexpr bool SameOriginalFourSampleRectangle(
    OriginalSampleLayout a,OriginalSampleLayout b) noexcept {
  if(a.samples==4u && b.samples==1u){const auto t=a;a=b;b=t;}
  if(a.samples!=1u || b.samples!=4u ||
     !a.width || !a.height || !b.width || !b.height ||
     a.width>8192u || a.height>8192u || b.width>8192u || b.height>8192u ||
     a.pitch<a.width || b.pitch<b.width ||
     a.pitch>16384u || b.pitch>16384u || a.base_tile!=b.base_tile ||
     a.base_tile>=2048u ||
     uint64_t(b.width)*2u!=a.width || uint64_t(b.height)*2u!=a.height ||
     uint64_t(b.pitch)*2u!=a.pitch)return false;
  return Original32BitSampleRange(a.pitch,a.height,a.samples,a.base_tile).has_value();
}

} // namespace hulk::eor::gpu
