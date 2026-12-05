#pragma once
#include "eor_anim_accumulation.h"
#include <cstdlib>

inline void TestOriginalAnimationAccumulation() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  OriginalAnimationVector translation{2.f,4.f,6.f},rotation{1.f,2.f,3.f};
  const OriginalAnimationVector sample{4.f,5.f,6.f},scale{2.f,3.f,4.f},reference{};
  AccumulateOriginalAnimationChannels(translation,rotation,sample,4.f,scale,2.f,.5f,.5f,1u,2u,false,false,reference);
  check((translation==OriginalAnimationVector{6.f,2.f,3.f}));
  check((rotation==OriginalAnimationVector{1.f,6.f,3.f}));
  AccumulateOriginalAnimationChannels(translation,rotation,sample,4.f,scale,2.f,.5f,.5f,0x101u,2u,true,true,reference);
  check((translation==OriginalAnimationVector{7.f,2.f,3.f}));
  check((rotation==OriginalAnimationVector{.5f,7.f,1.5f}));
  AccumulateOriginalAnimationChannels(translation,rotation,sample,4.f,scale,2.f,1.f,1.f,0u,0u,false,false,reference);
  check(translation==reference && rotation==reference);
  bool rejected=false;
  try{AccumulateOriginalAnimationChannels(translation,rotation,sample,4.f,scale,2.f,1.f,1.f,0u,4u,false,false,reference);}catch(const std::out_of_range&){rejected=true;}
  check(rejected);
}
