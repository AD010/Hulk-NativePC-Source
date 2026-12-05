#pragma once
#include "eor_anim_vector_interpolation.h"
#include <cstdlib>

inline void TestOriginalAnimationVectorInterpolation() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  VectorSampleInterval state{0.f,2.f,.5f,-1.f,1,{1.f,2.f,3.f},{0.f,0.f,0.f},{0.f,0.f,0.f},{5.f,6.f,7.f}};
  unsigned calls=0;
  auto refresh=[&](VectorSampleInterval& s,float frame){++calls;s.begin=frame;s.end=frame+2.f;s.inverse_duration=.5f;};
  check((InterpolateOriginalVector(state,1.f,refresh)==std::array<float,3>{3.f,4.f,5.f}));
  check(state.last_frame==1.f && !calls);
  state.linear=0;
  check((InterpolateOriginalVector(state,0.f,refresh)==state.first));
  check((InterpolateOriginalVector(state,2.f,refresh)==state.last));
  check((InterpolateOriginalVector(state,1.f,refresh)==std::array<float,3>{3.f,4.f,5.f}));
  state.tangent_first={4.f,8.f,12.f};
  check((InterpolateOriginalVector(state,1.f,refresh)==std::array<float,3>{3.5f,5.f,6.5f}));
  check((InterpolateOriginalVector(state,3.f,refresh)==state.first));
  check(calls==1 && state.last_frame==3.f);
}
