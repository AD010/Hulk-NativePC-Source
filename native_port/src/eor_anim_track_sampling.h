#pragma once
#include "eor_anim_sample.h"
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <stdexcept>

namespace hulk::eor::shared_anim {
// USA 825F0418. Resource flags bit10 selects the analytic path.
// ReadWord resolves original 32-bit tokens; no native pointer cast.
// The original requires a valid resource and frame index for table reads.
template<class Ops> float SampleOriginalTrackAngle(std::uint32_t track,Ops& ops) {
  if(!ops.ReadByte(track+12u))return 0.f;
  const auto resource=ops.ReadWord(track+168u);
  const auto load=[&](std::uint32_t addr){return std::bit_cast<float>(ops.ReadWord(addr));};
  const float frame=load(track+84u);
  const auto count=ops.ReadWord(resource+20u);
  const auto last=std::bit_cast<std::int32_t>(count-1u);
  if(ops.ReadWord(resource+112u)&0x400u) {
    const float phase=frame/static_cast<float>(last);
    const float scaled=phase*load(resource+48u);
    return scaled*load(resource+140u);
  }
  if(!std::isfinite(frame)||frame>=2147483648.f||frame< -2147483648.f)
    throw std::out_of_range("animation angle frame conversion");
  const auto index=static_cast<std::int32_t>(frame);
  const float fraction=frame-static_cast<float>(index);
  const auto tagged=ops.ReadWord(resource+56u);
  const auto data=tagged&1u?tagged&~1u:ops.ReadWord(tagged);
  float value;
  if(index>=last) value=load(data+count*4u-4u);
  else {
    const auto at=data+static_cast<std::uint32_t>(index)*4u;
    value=load(at);
    const auto second=tagged&1u?tagged&~1u:ops.ReadWord(tagged);
    const float delta=load(second+static_cast<std::uint32_t>(index)*4u+4u)-value;
    value=std::fma(delta,fraction,value);
  }
  return std::fma(load(resource+140u),value,load(resource+52u));
}
// USA 825F23B8. Bit12 selects analytic vector; otherwise calls the
// recovered 825F1798 selector. The callback owns its actual decoder.
template<class Ops,class Sample> std::array<float,3> SampleOriginalMotionVector(
    std::uint32_t track,Ops& ops,Sample& sample) {
  const auto flags=ops.ReadWord(track+8u);
  const auto resource=ops.ReadWord(track+168u);
  std::array<float,3> result{};
  if(!(flags&7u))return result;
  if(flags&0x1000u) {
    const auto load=[&](std::uint32_t addr){return std::bit_cast<float>(ops.ReadWord(addr));};
    const auto last=std::bit_cast<std::int32_t>(ops.ReadWord(resource+20u)-1u);
    const float phase=load(track+84u)/static_cast<float>(last);
    for(unsigned i=0;i<3u;++i)result[i]=load(resource+68u+i*4u)*phase;
  }else result=sample();
  for(unsigned i=0;i<3u;++i)if(!(flags&(1u<<i)))result[i]=0.f;
  return result;
}
// Connect the recovered selector directly; the backend supplies resource
// memory and owns a compressed-vector decoder for the scratch token.
template<class Ops> std::array<float,3> SampleOriginalMotionVector(
    std::uint32_t model,std::uint32_t track,Ops& ops) {
  auto sample=[&] {
    const auto words=SampleOriginalTrack<false>(model,track,ops);
    return std::array<float,3>{std::bit_cast<float>(words[0]),
      std::bit_cast<float>(words[1]),std::bit_cast<float>(words[2])};
  };
  return SampleOriginalMotionVector(track,ops,sample);
}
// USA 825F4D38..825F4D74. Unlinked, not already updated track only.
// Pending offset +140 is consumed, then the original upper bound applies.
// End-of-track modes and event handling are outside this region.
inline float AdvanceOriginalUnlinkedFrame(float previous,float owner_rate,
    float track_rate,float source_rate,float step,float maximum,float& pending) noexcept {
  const float rate=track_rate*owner_rate;
  const float combined=rate*source_rate;
  const float delta=std::fma(combined,step,pending);
  pending=0.f;
  const float frame=delta+previous;
  return frame>maximum?maximum:frame;
}
} // namespace hulk::eor::shared_anim
