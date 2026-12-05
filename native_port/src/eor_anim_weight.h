#pragma once
#include <cstdint>

namespace hulk::eor::shared_anim {
// Logical fields of the original track; not a native ABI or a packed
// guest-memory structure. Names describe operations, not recovered RTTI.
struct TrackWeightState {
  float sentinel92,weight100,parameter104,parameter108,elapsed112,
      start116,target120,duration124,parameter128,parameter132;
  std::uint8_t mode204;
};
// USA 825F3728. Activate is the still-unrecovered 825F2A18 call.
// It can modify the track; the original writes the sentinel after it.
template<class Activate> void ApplyTrackWeight(TrackWeightState& s,float value,
    std::uint32_t flags,Activate& activate) {
  const float old=s.weight100;
  if(flags&255u){s.start116=value;s.target120=value;s.mode204=0;}
  s.weight100=value;
  if(old==0.f) {
    if(value!=0.f){activate(true);s.sentinel92=-1.f;}
  }else if(value==0.f)activate(false);
}
// USA 825F3820: change target only if different. Equal target leaves
// parameters, mode and activity untouched (including signed zero).
template<class Activate> void SetTrackWeightTarget(TrackWeightState& s,float value,
    float p104,float p108,Activate& activate) {
  if(value==s.target120)return;
  s.target120=value;s.parameter104=p104;s.parameter108=p108;s.mode204=2;
  if(value!=0.f)activate(true);
}
// USA 825F3860. Single-precision subtraction, conditional negation and
// multiplication are distinct operations. Zero duration invokes 3728.
template<class Activate> void BlendTrackWeight(TrackWeightState& s,float value,
    float scale,float p128,float p132,Activate& activate) {
  if(value==s.target120)return;
  const float old=s.weight100;
  float delta=old-value;
  s.target120=value;s.parameter128=p128;s.parameter132=p132;
  s.elapsed112=0.f;s.mode204=1;s.start116=old;
  if(delta<0.f)delta=-delta;
  const float duration=delta*scale;
  if(duration==0.f){ApplyTrackWeight(s,value,1u,activate);return;}
  s.duration124=duration;
  if(value!=0.f)activate(true);
}
} // namespace hulk::eor::shared_anim
