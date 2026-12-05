#pragma once
#include "eor_anim_motion_finalize.h"
#include <cstdlib>

inline void TestOriginalAnimationMotionFinalize() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  OriginalAnimationMotionResult state{{},{},99u,0xffffffffu,12u};
  OriginalAnimationVector position{10.f,20.f,30.f},rotation{},scale{2.f,3.f,4.f};
  const OriginalAnimationVector translation{1.f,2.f,3.f},angles{2.f,0.f,0.f};
  unsigned calls=0;
  auto trig=[&](float angle){check(angle==1.f);++calls;return std::array<float,2>{1.f,0.f};};
  check(FinalizeOriginalAnimationMotion(state,translation,angles,&position,&rotation,&scale,0u,77u,trig));
  check((position==OriginalAnimationVector{12.f,8.f,36.f}));
  check((rotation==OriginalAnimationVector{2.f,0.f,0.f}));
  check((state.translation==OriginalAnimationVector{2.f,-12.f,6.f}));
  check(state.angles==angles && state.previous_token==77u && state.frame40==0xffffffffu && state.frame44==0xffffffffu && calls==1u);
  rotation={};state.frame40=5u;
  check(FinalizeOriginalAnimationMotion(state,translation,angles,nullptr,&rotation,nullptr,5u,77u,trig));
  check(state.translation==translation && rotation==angles && state.previous_token==0u && calls==1u);
  position={};
  check(FinalizeOriginalAnimationMotion(state,translation,angles,&position,nullptr,&scale,1u,77u,trig));
  check((position==OriginalAnimationVector{2.f,6.f,12.f}));
  check(state.translation==position && calls==1u);
  check(!FinalizeOriginalAnimationMotion(state,translation,angles,&position,nullptr,nullptr,1u,77u,trig));
}
