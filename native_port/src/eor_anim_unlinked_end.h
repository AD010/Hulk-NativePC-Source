#pragma once
#include "eor_anim_update_samples.h"
#include <cmath>
#include <stdexcept>

namespace hulk::eor::shared_anim {
// USA 825F4D74..825F50A0, before the common exit at 825F52BC.
// Unlinked frame was already advanced and upper-clamped. Return the
// original pending-removal flag; removal itself is a separate call.
// Callers must own all range payloads and decoder storage. Valid finite
// original frames only; nonprogressing malformed wraps are rejected.
template<class Ops> bool FinishOriginalUnlinkedFrame(std::uint32_t owner,
    std::uint32_t track,std::uint32_t emit,std::uint32_t motion,
    OriginalTrackSampleStart& state,Ops& ops) {
  const auto load=[&]{return std::bit_cast<float>(ops.ReadWord(track+84u));};
  const auto store=[&](float frame){ops.WriteWord(track+84u,std::bit_cast<std::uint32_t>(frame));};
  const auto append=[&](float start,float end){ops.AppendRange(track,start,end);};
  const auto callback=[&]{if(const auto cb=ops.ReadWord(track+64u))ops.EndCallback(cb,ops.ReadWord(track+68u));};
  const float frame=load(),last=state.last_frame;
  if(!std::isfinite(frame)||!std::isfinite(last))throw std::out_of_range("animation frame boundary");
  const bool forward=frame>last;
  if(!forward && !(frame<0.f)) {if(emit&255u)append(state.prior_frame,frame);return false;}
  const float boundary=forward?last:0.f,opposite=forward?0.f:last;
  const auto mode=ops.ReadByte(track+13u);
  ops.WriteByte(track+205u,1u);
  if(mode>=3u)return false;
  if(mode==2u){store(boundary);callback();return forward;}
  if(mode==1u){
    store(boundary);
    if(forward&&(emit&255u))append(state.prior_frame,boundary);
    callback();
    if(!forward&&(emit&255u))append(state.prior_frame,load());
    return false;
  }
  if(emit&255u)append(state.prior_frame,boundary);
  if(motion&255u){
    state.prior_frame=load();
    store(boundary);
    FinishOriginalTrackSamples(owner,track,1u,state,ops);
    store(opposite);
    state.sample=ops.SampleMotionVector(owner,track);
    state.angle=ops.SampleMotionAngle(owner,track);
    store(state.prior_frame);
  }
  if(last==0.f)store(0.f);
  else {
    if(last<0.f)throw std::out_of_range("animation period");
    while(forward?load()>last:load()<0.f) {
      const float previous=load();
      const float next=forward?previous-last:previous+last;
      if(forward?!(next<previous):!(next>previous))throw std::out_of_range("nonprogressing animation wrap");
      store(next);
    }
  }
  if(forward){if(load()<0.f)store(0.f);}
  else if(!(load()<last))store(last);
  if(emit&255u)append(opposite,load());
  return false;
}
} // namespace hulk::eor::shared_anim
