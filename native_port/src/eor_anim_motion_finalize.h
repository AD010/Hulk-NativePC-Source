#pragma once
#include "eor_anim_transform_math.h"
#include "eor_anim_trig.h"
#include "eor_anim_track_policy.h"

namespace hulk::eor::shared_anim {
// Logical fields of the original animation owner, not its packed ABI.
struct OriginalAnimationMotionResult {
  OriginalAnimationVector translation,angles;
  std::uint32_t previous_token,frame40,frame44;
};
// USA 825F5DBC..825F5FA8 (exclusive of event dispatch). Inputs are the
// already accumulated temporary vectors. Null position suppresses scale
// and rotation, but not angle update or the final owner writes. SineCosine
// supplies the two original rounded values; the trig owner is not replaced.
// The original requires scale if position is present; reject invalid
// native inputs and nonprogressing angles instead of dereferencing/hanging.
template<class SineCosine> bool FinalizeOriginalAnimationMotion(
    OriginalAnimationMotionResult& state,OriginalAnimationVector translation,
    const OriginalAnimationVector& angles,OriginalAnimationVector* position,
    OriginalAnimationVector* rotation,const OriginalAnimationVector* scale,
    std::uint32_t frame,std::uint32_t owner_token,SineCosine& sine_cosine) {
  if(position) {
    if(!scale)return false;
    for(unsigned i=0;i<3u;++i)translation[i]=(*scale)[i]*translation[i];
    if(rotation) {
      OriginalAnimationVector axis_angles{};
      for(unsigned i=0;i<3u;++i)axis_angles[i]=std::fma(angles[i],.5f,(*rotation)[i]);
      for(unsigned i=0;i<3u;++i) {
        if(axis_angles[i]==0.f)continue;
        const auto values=sine_cosine(axis_angles[i]);
        translation=TransformOriginalAnimationVector(translation,OriginalAnimationAxisMatrix(i,values[0],values[1]));
      }
    }
    for(unsigned i=0;i<3u;++i)(*position)[i]+=translation[i];
  }
  if(rotation) {
    for(unsigned i=0;i<3u;++i)(*rotation)[i]+=angles[i];
    if(!WrapOriginalAnimationAngles(*rotation))return false;
  }
  state.previous_token=OriginalTrackPreviousToken(frame,state.frame40,owner_token);
  state.translation=translation;state.angles=angles;
  state.frame40=state.frame44=0xffffffffu;
  return true;
}
// Fully recovered math path; no externally supplied trig values.
inline bool FinalizeOriginalAnimationMotion(
    OriginalAnimationMotionResult& state,OriginalAnimationVector translation,
    const OriginalAnimationVector& angles,OriginalAnimationVector* position,
    OriginalAnimationVector* rotation,const OriginalAnimationVector* scale,
    std::uint32_t frame,std::uint32_t owner_token) {
  auto trig=OriginalAnimationSinCos;
  return FinalizeOriginalAnimationMotion(state,translation,angles,position,rotation,scale,frame,owner_token,trig);
}
} // namespace hulk::eor::shared_anim
