#pragma once
#include "eor_anim_weight.h"
#include <cmath>

namespace hulk::eor::shared_anim {
// USA 82608390. Preserve each binary32 rounding and the original
// fused operations. The step is supplied by the original timing owner.
inline float ApproachTrackWeight(float target,float current,float speed,
    float tolerance,float step) noexcept {
  if(current==target)return target;
  const float x=step*speed;
  const float square=x*x;
  const float fourth=square*square;
  const float half_square=square*.5f;
  const float correction=std::fma(fourth,.25f,-half_square);
  const float amount=correction+x;
  if(!(amount<1.f))return target;
  const float difference=target-current;
  const float candidate=std::fma(difference,amount,current);
  float remaining=candidate-target;
  if(remaining<0.f)remaining=-remaining;
  return remaining>tolerance?candidate:target;
}
// USA 825F38D0. Mode 1 evaluates the original cubic with endpoint
// slopes +128/+132. Mode 2 uses 82608390, not an exponential surrogate.
// ApplyTrackWeight retains the independently recovered activation call.
// Valid finite, progressing animation state is an original precondition.
inline float ClampOriginalWeightUnit(float value) noexcept {
  if(value<0.f)return 0.f;
  if(value>1.f)return 1.f;
  return value;
}
template<class Activate> void UpdateTrackWeight(TrackWeightState& state,
    float rate,float step,Activate& activate) {
  float value=state.weight100;
  if(state.mode204==1u) {
    const float speed=rate/state.duration124;
    const float phase=ClampOriginalWeightUnit(std::fma(speed,step,state.elapsed112));
    state.elapsed112=phase;
    const float three_minus_end=3.f-state.parameter132;
    const float slopes=state.parameter128+state.parameter132;
    const float quadratic=-std::fma(state.parameter128,2.f,-three_minus_end);
    const float cubic=slopes-2.f;
    const float polynomial=std::fma(cubic,phase,quadratic);
    const float linear=std::fma(polynomial,phase,state.parameter128);
    const float amount=ClampOriginalWeightUnit(linear*phase);
    const float difference=state.target120-state.start116;
    value=std::fma(difference,amount,state.start116);
    if(phase==1.f)state.elapsed112=0.f;
  }else if(state.mode204==2u) {
    const float speed=state.parameter104*rate;
    value=ApproachTrackWeight(state.target120,state.weight100,speed,state.parameter108,step);
  }
  if(value==state.target120)state.mode204=0u;
  ApplyTrackWeight(state,value,0u,activate);
}
} // namespace hulk::eor::shared_anim
