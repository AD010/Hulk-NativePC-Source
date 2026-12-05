#pragma once
#include <array>
#include <cmath>
#include <cstdint>

namespace hulk::eor::shared_anim {
// Logical view of the 132-byte compressed vector decoder; not a packed
// object or a live guest ABI. USA 826E08C0. Refresh is 826E0728 and must
// update the active keyframe interval and its coefficients.
struct VectorSampleInterval {
  float begin,end,inverse_duration,last_frame;
  std::uint8_t linear;
  std::array<float,3> first,tangent_first,tangent_last,last;
};
template<class Refresh> std::array<float,3> InterpolateOriginalVector(
    VectorSampleInterval& state,float frame,Refresh& refresh) {
  if(frame>state.end || frame<state.begin)refresh(state,frame);
  const float t=(frame-state.begin)*state.inverse_duration;
  state.last_frame=frame;
  std::array<float,3> out{};
  if(state.linear) {
    for(unsigned i=0;i<3;++i) {
      const float delta=state.last[i]-state.first[i];
      const float scaled=delta*t;
      out[i]=state.first[i]+scaled;
    }
  }else {
    const float square=t*t;
    const float cube=square*t;
    const float triple_square=square*3.f;
    const float double_cube=cube*2.f;
    const float first_tangent=-std::fma(square,2.f,-cube)+t;
    const float last_tangent=cube-square;
    const float first_weight=(double_cube-triple_square)+1.f;
    const float last_weight=triple_square-double_cube;
    for(unsigned i=0;i<3;++i) {
      const float a=first_weight*state.first[i];
      const float b=first_tangent*state.tangent_first[i];
      const float c=last_weight*state.last[i];
      const float d=last_tangent*state.tangent_last[i];
      out[i]=((a+b)+c)+d;
    }
  }
  return out;
}
} // namespace hulk::eor::shared_anim
