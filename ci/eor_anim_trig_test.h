#pragma once
#include "eor_anim_motion_finalize.h"
#include <cstdlib>

inline void TestOriginalAnimationTrig() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  check(std::bit_cast<std::uint64_t>(OriginalAnimationSin(-0.))==0x8000000000000000ull);
  check(OriginalAnimationCos(-0.)==1.);
  check(std::bit_cast<std::uint64_t>(OriginalAnimationSin(220000000.))==0xfff8000000000000ull);
  check(std::bit_cast<std::uint64_t>(OriginalAnimationCos(220000000.))==0xfff8000000000000ull);
  check(std::abs(OriginalAnimationSin(1.)-0.8414709848078965)<1e-15);
  check(std::abs(OriginalAnimationCos(1.)-0.5403023058681398)<1e-15);
  OriginalAnimationMotionResult state{{},{},0u,0u,0u};
  OriginalAnimationVector p{},r{},scale{1.f,1.f,1.f};
  check(FinalizeOriginalAnimationMotion(state,{1.f,0.f,0.f},{0.f,0.f,2.f},&p,&r,&scale,1u,7u));
  const auto sc=OriginalAnimationSinCos(1.f);
  check(p[0]==sc[1] && p[1]==sc[0] && p[2]==0.f && r[2]==2.f);
  check(state.previous_token==7u && state.frame40==0xffffffffu && state.frame44==0xffffffffu);
}
