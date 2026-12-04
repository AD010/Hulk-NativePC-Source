#pragma once
#include <cstdint>
#include <optional>

namespace hulk::eor::gpu {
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
  const auto tiles=((uint64_t(a.pitch)+79u)/80u)*((uint64_t(a.height)+15u)/16u);
  return tiles && uint64_t(a.base_tile)+tiles<=2048u;
}
// Offscreen render images usually retain their original EoR dimensions.
// Only the already-proven 1x/4x sample rectangle handoff may share the
// native screen lattice: half the physical screen in each dimension.
struct NativeSampleGrid {
  uint32_t width=0,height=0;
  constexpr bool operator==(const NativeSampleGrid&) const noexcept=default;
};
inline constexpr std::optional<NativeSampleGrid> MapOriginalOffscreenSampleGrid(
    NativeSampleGrid source,NativeSampleGrid screen,NativeSampleGrid physical,
    bool relayout_participant,uint32_t samples) noexcept {
  if(!source.width || !source.height || !screen.width || !screen.height ||
     !physical.width || !physical.height || source==screen)return {};
  if(relayout_participant && samples==4u &&
     uint64_t(source.width)*2u==screen.width &&
     uint64_t(source.height)*2u==screen.height) {
    if((physical.width&1u) || (physical.height&1u))return {};
    return NativeSampleGrid{physical.width/2u,physical.height/2u};
  }
  return source;
}
struct NativeSampleAddress {uint32_t x,y,sample;};
inline constexpr NativeSampleAddress SingleToFourSource(
    uint32_t x,uint32_t y,uint32_t sample) noexcept {
  return {2u*x+(sample&1u),2u*y+(sample>>1u),0u};
}
inline constexpr NativeSampleAddress FourToSingleSource(uint32_t x,uint32_t y) noexcept {
  return {x/2u,y/2u,(x&1u)|((y&1u)<<1u)};
}
} // namespace hulk::eor::gpu
