#pragma once
#include <array>
#include <bit>
#include <cstdint>

namespace hulk::eor::shared_anim {
// USA 825F4C74..825F4D38. Logical frame and sample state, not an ABI.
// SampleVector/Angle may update decoder caches. Preserve the original
// call order and re-read the track fields after both operations.
enum class OriginalTrackFramePath { Advance, Linked, AlreadyUpdated };
struct OriginalTrackSampleStart {
  std::array<float,3> sample{},delta{};
  float angle=0.f,angular_delta=0.f,prior_frame=0.f,saved_frame=0.f,last_frame=0.f;
  OriginalTrackFramePath path=OriginalTrackFramePath::Advance;
};
template<class Ops> OriginalTrackSampleStart BeginOriginalTrackSamples(
    std::uint32_t owner,std::uint32_t track,Ops& ops) {
  const auto load=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  OriginalTrackSampleStart result;
  if(load(track+88u)==-1.f)ops.WriteWord(track+88u,ops.ReadWord(track+84u));
  if(ops.ReadWord(track+144u)==0xffffffffu && ops.ReadWord(track+76u)==ops.FrameStamp()) {
    result.saved_frame=load(track+84u);
    ops.WriteWord(track+84u,ops.ReadWord(track+88u));
  }
  result.sample=ops.SampleMotionVector(owner,track);
  result.angle=ops.SampleMotionAngle(owner,track);
  const auto resource=ops.ReadWord(track+168u);
  const auto link=ops.ReadWord(track+144u);
  result.prior_frame=load(track+84u);
  result.last_frame=static_cast<float>(std::bit_cast<std::int32_t>(ops.ReadWord(resource+20u)-1u));
  if(link!=0xffffffffu)result.path=OriginalTrackFramePath::Linked;
  else if(ops.ReadWord(track+76u)==ops.FrameStamp())result.path=OriginalTrackFramePath::AlreadyUpdated;
  return result;
}
// USA 825F537C..825F53EC. Delta dispatch after time processing. Do
// not sample again when the low-byte motion flag is clear. The backend
// owns the same resource and scratch data as the initial sample.
template<class Ops> void FinishOriginalTrackSamples(std::uint32_t owner,
    std::uint32_t track,std::uint32_t motion,OriginalTrackSampleStart& state,Ops& ops) {
  if(!(motion&255u))return;
  const auto next=ops.SampleMotionVector(owner,track);
  std::array<float,3> delta{};
  for(unsigned i=0;i<3u;++i)delta[i]=next[i]-state.sample[i];
  const float angle=ops.SampleMotionAngle(owner,track);
  ops.AccumulateMotionDelta(track,state.delta,state.angular_delta,delta,state.angle,angle);
}
} // namespace hulk::eor::shared_anim
