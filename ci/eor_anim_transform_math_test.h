#pragma once
#include "eor_anim_transform_math.h"
#include <bit>
#include <cstdlib>
#include <limits>

inline void TestOriginalAnimationTransformMath() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  const OriginalAnimationVector v{1.f,2.f,3.f};
  const auto x=OriginalAnimationAxisMatrix(0u,1.f,0.f);
  const auto y=OriginalAnimationAxisMatrix(1u,1.f,0.f);
  const auto z=OriginalAnimationAxisMatrix(2u,1.f,0.f);
  check((TransformOriginalAnimationVector(v,x)==OriginalAnimationVector{1.f,-3.f,2.f}));
  check((TransformOriginalAnimationVector(v,y)==OriginalAnimationVector{3.f,2.f,-1.f}));
  check((TransformOriginalAnimationVector(v,z)==OriginalAnimationVector{-2.f,1.f,3.f}));
  auto translated=OriginalAnimationAxisMatrix(0u,0.f,1.f);
  translated[12]=4.f;translated[13]=-2.f;translated[14]=5.f;
  check((TransformOriginalAnimationVector(v,translated)==OriginalAnimationVector{5.f,0.f,8.f}));
  constexpr float pi=0x1.921fb6p+1f,tau=0x1.921fb6p+2f;
  OriginalAnimationVector a{-pi,pi,-0.f};
  check(WrapOriginalAnimationAngles(a) && a[0]==-pi && a[1]==pi && std::bit_cast<std::uint32_t>(a[2])==0x80000000u);
  a={tau,-tau,0.f};
  check((WrapOriginalAnimationAngles(a) && a==OriginalAnimationVector{}));
  a={std::numeric_limits<float>::infinity(),0.f,0.f};
  check(!WrapOriginalAnimationAngles(a));
  a={std::numeric_limits<float>::max(),0.f,0.f};
  check(!WrapOriginalAnimationAngles(a));
}
