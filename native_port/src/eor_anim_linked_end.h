#pragma once
#include "eor_anim_update_samples.h"

namespace hulk::eor::shared_anim {
// USA 825F50A0..825F52BC (linked entry at 825F50A8). The already
// updated path uses the saved frame from the initial sample. The linked
// path obtains its phase from the original primary-table lookup and
// synchronization operation. These backend operations own the track.
// Compare the two directional distances using the original FP32 order;
// the strict comparison chooses the backward direction on a tie.
template<class Ops> void FinishOriginalLinkedFrame(std::uint32_t owner,
    std::uint32_t track,std::uint32_t emit,std::uint32_t motion,
    OriginalTrackSampleStart& state,Ops& ops) {
  const auto store=[&](float value){ops.WriteWord(track+84u,std::bit_cast<std::uint32_t>(value));};
  float target=state.saved_frame;
  if(state.path==OriginalTrackFramePath::Linked) {
    const auto linked=ops.FindPrimaryTrack(owner,ops.ReadWord(track+144u));
    target=ops.SynchronizedFrame(owner,track,linked);
  }
  const float previous=state.prior_frame,last=state.last_frame;
  if(target==previous)return;
  float forward,backward;
  if(target>previous) {forward=target-previous;backward=(last-target)+previous;}
  else {forward=(last-previous)+target;backward=previous-target;}
  const float current=std::bit_cast<float>(ops.ReadWord(track+84u));
  const bool wrap_forward=forward<backward && target<current;
  const bool wrap_backward=!(forward<backward) && target>current;
  if(wrap_forward||wrap_backward) {
    const float boundary=wrap_forward?last:0.f,opposite=wrap_forward?0.f:last;
    store(boundary);
    if(emit&255u){ops.AppendRange(track,previous,boundary);ops.AppendRange(track,opposite,target);}
    if(motion&255u) {
      FinishOriginalTrackSamples(owner,track,1u,state,ops);
      store(opposite);
      state.sample=ops.SampleMotionVector(owner,track);
      state.angle=ops.SampleMotionAngle(owner,track);
    }
  }else if(emit&255u)ops.AppendRange(track,previous,target);
  store(target);
}
} // namespace hulk::eor::shared_anim
