#pragma once
#include <cstdint>
#include <optional>
#include <set>
#include <utility>

namespace hulk::eor::gpu {
// Offscreen render images usually retain their original EoR dimensions.
// Only the already-proven 1x/4x sample rectangle handoff may share the
// native screen lattice: half the physical screen in each dimension.
// Odd physical edges allocate a final partially occupied sample quad;
// only the synthetic padding samples use edge replication.
struct NativeSampleGrid {
  uint32_t width=0,height=0;
  constexpr bool operator==(const NativeSampleGrid&) const noexcept=default;
};
// ceil(n/2) without overflow, shared by allocation and transfer validation.
inline constexpr NativeSampleGrid NativeFourSampleGrid(NativeSampleGrid single) noexcept {
  return {single.width/2u+single.width%2u,single.height/2u+single.height%2u};
}
inline constexpr bool MatchesNativeFourSampleGrid(NativeSampleGrid single,NativeSampleGrid four) noexcept {
  return single.width && single.height && four==NativeFourSampleGrid(single);
}
inline constexpr bool NeedsNativeSampleEdgePadding(NativeSampleGrid single) noexcept {
  return (single.width&1u) || (single.height&1u);
}
inline constexpr std::optional<NativeSampleGrid> MapOriginalOffscreenSampleGrid(
    NativeSampleGrid source,NativeSampleGrid screen,NativeSampleGrid physical,
    bool relayout_participant,uint32_t samples) noexcept {
  if(!source.width || !source.height || !screen.width || !screen.height ||
     !physical.width || !physical.height || source==screen)return {};
  if(relayout_participant && samples==4u &&
     uint64_t(source.width)*2u==screen.width &&
     uint64_t(source.height)*2u==screen.height) {
    return NativeFourSampleGrid(physical);
  }
  return source;
}
// Native allocation closure for source-proven simultaneous attachment
// grids. Pairs are admitted only after equal original extent and sample
// count were independently verified. No EDRAM tile or GPU register is
// consulted by this closure. An unrelated offscreen image remains native
// at its authored size, even if its dimensions happen to match.
inline void PropagateNativeSampleGridOwners(
    std::set<uint32_t>& owners,
    const std::set<std::pair<uint32_t,uint32_t>>& paired) {
  bool changed;
  do {
    changed=false;
    for(const auto& [a,b]:paired) {
      if(!a || !b)continue;
      if(owners.contains(a))changed=owners.insert(b).second || changed;
      if(owners.contains(b))changed=owners.insert(a).second || changed;
    }
  } while(changed);
}
struct NativeSampleAddress {uint32_t x,y,sample;};
inline constexpr NativeSampleAddress SingleToFourSource(
    uint32_t x,uint32_t y,uint32_t sample) noexcept {
  return {2u*x+(sample&1u),2u*y+(sample>>1u),0u};
}
// Mirrors the padded GPU fragment variants. Only out-of-range padding
// addresses are clamped. Every real full-resolution pixel retains its
// own sample and is recovered by FourToSingleSource without resampling.
inline constexpr std::optional<NativeSampleAddress> PaddedSingleToFourSource(
    NativeSampleGrid single,uint32_t x,uint32_t y,uint32_t sample) noexcept {
  const auto four=NativeFourSampleGrid(single);
  if(!single.width || !single.height || x>=four.width || y>=four.height || sample>=4u)return {};
  auto p=SingleToFourSource(x,y,sample);
  if(p.x>=single.width)p.x=single.width-1u;
  if(p.y>=single.height)p.y=single.height-1u;
  return p;
}
inline constexpr NativeSampleAddress FourToSingleSource(uint32_t x,uint32_t y) noexcept {
  return {x/2u,y/2u,(x&1u)|((y&1u)<<1u)};
}
} // namespace hulk::eor::gpu
