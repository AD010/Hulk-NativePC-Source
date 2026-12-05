#pragma once
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace hulk::eor::shared_anim {
// Original 32-bit layout witnesses, not native C++ objects. The vtable word
// is an opaque identity supplied by the caller, NEVER a host vptr. Preserve
// all bytes not initialized by the actual constructor (including padding).
inline void StoreOriginalWord(std::span<std::byte> bytes,std::size_t offset,
                              std::uint32_t value) noexcept {
  for(unsigned i=0;i<4;++i)bytes[offset+i]=std::byte((value>>(24u-8u*i))&255u);
}
inline void InitAnimationObject32(std::span<std::byte,164> bytes,
                                  std::uint32_t vtable_identity) noexcept {
  StoreOriginalWord(bytes,0,vtable_identity);
  // USA 825F3D20, two 826B1838 table constructors at +48/+56.
  for(const auto offset:std::array<unsigned,23>{4,8,12,16,20,24,28,48,52,56,60,
      64,76,80,112,116,120,124,128,132,148,152,160})
    StoreOriginalWord(bytes,offset,0u);
  for(const auto offset:{32u,36u,40u,44u})StoreOriginalWord(bytes,offset,0xffffffffu);
  for(const auto offset:{68u,72u})StoreOriginalWord(bytes,offset,0x3f800000u);
  bytes[85]=std::byte{1};bytes[86]=std::byte{0};bytes[87]=std::byte{1};
  bytes[144]=std::byte{1};
}
// USA 825F6430, called when 825F43A8 creates a new 212-byte track.
inline void InitAnimationTrack32(std::span<std::byte,212> bytes) noexcept {
  StoreOriginalWord(bytes,0,0x42700000u); // 60.0
  for(const auto offset:{4u,36u,40u,44u})StoreOriginalWord(bytes,offset,0x3f800000u);
  StoreOriginalWord(bytes,8,253u);
  bytes[12]=std::byte{0};bytes[13]=std::byte{0};bytes[14]=std::byte{1};
  for(const auto offset:{16u,20u,168u,184u,188u})StoreOriginalWord(bytes,offset,0u);
  for(const auto offset:{24u,28u})StoreOriginalWord(bytes,offset,0x3da3d70au);
  StoreOriginalWord(bytes,32,0x3c23d70au);
}
// Original +84/+88 track fields and the resource +20 frame count.
// Native state is deliberately independent of the original pointer layout.
struct TrackPhaseState {
  float frame,secondary_frame;
  std::uint32_t stamp;
  float rate0,rate96;
  std::uint8_t flag13;
};
inline float FrameCountMinusOne(std::uint32_t count) noexcept {
  return static_cast<float>(std::bit_cast<std::int32_t>(count-1u));
}
// USA 825F1320 / 825F1388, lookup is separately resolved by the caller.
// Zero divisor is NOT replaced: the original performs IEEE division.
inline float ReadTrackPhase(const TrackPhaseState* track,std::uint32_t count) noexcept {
  return track?track->frame/FrameCountMinusOne(count):0.f;
}
inline float ReadSecondaryTrackPhase(const TrackPhaseState* track,std::uint32_t count) noexcept {
  return track && track->secondary_frame!=-1.f?
      track->secondary_frame/FrameCountMinusOne(count):0.f;
}
// USA 825F1400. Return false only when native callers violate the finite,
// progressing-wrap contract. Do not call this a complete failure-path port.
// No epsilon, modulo replacement, or clamp on the ordinary positive path.
inline bool SetTrackPhase(TrackPhaseState* track,std::uint32_t count,float phase,
    std::uint32_t stamp_flag,std::uint32_t secondary_flag,std::uint32_t stamp,
    float object_rate,float step) noexcept {
  if(!track)return true;
  const float period=FrameCountMinusOne(count);
  track->frame=period*phase;
  if(stamp_flag&255u)track->stamp=stamp;
  if(!(secondary_flag&255u))return true;
  const float rate_product=track->rate96*object_rate;
  const float rate=rate_product*track->rate0;
  // fnmsubs: negate the rounded fused product-minus-frame result.
  track->secondary_frame=-std::fma(rate,step,-track->frame);
  while(track->secondary_frame<0.f) {
    if(track->flag13 || period==0.f){track->secondary_frame=0.f;break;}
    const float next=track->secondary_frame+period;
    if(!(next>track->secondary_frame) || !std::isfinite(next))return false;
    track->secondary_frame=next;
  }
  return true;
}
} // namespace hulk::eor::shared_anim
