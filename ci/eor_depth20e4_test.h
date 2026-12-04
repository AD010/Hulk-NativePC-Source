#pragma once
#include "../native_port/src/eor_depth20e4.h"
#include <cassert>
#include <limits>

inline void TestDepth20e4() {
  using namespace hulk::eor::xdk;
  constexpr auto nearest=Depth20e4Rounding::NearestEven;
  constexpr auto trunc=Depth20e4Rounding::TowardZero;
  assert(DecodeDepth20e4(1)==std::ldexp(1.f,-34));
  assert(DecodeDepth20e4(0x100000)==std::ldexp(1.f,-14));
  assert(DecodeDepth20e4(0xf00000)==1.f);
  assert(DecodeDepth20e4(0xffffff)==2.f-std::ldexp(1.f,-20));
  assert(EncodeDepth20e4(-1.f,nearest)==0);
  assert(EncodeDepth20e4(std::numeric_limits<float>::quiet_NaN(),nearest)==0);
  assert(EncodeDepth20e4(std::numeric_limits<float>::infinity(),nearest)==0xffffffu);
  for(uint32_t code=0;code<=0xffffffu;++code) {
    const float guest=DecodeDepth20e4(code);
    const float host=Depth20e4ToHostD32(code);
    assert(host>=0.f && host<1.f && host*2.f==guest);
    assert(HostD32ToDepth20e4(host,nearest)==code);
    assert(HostD32ToDepth20e4(host,trunc)==code);
    if(code==0xffffffu)continue;
    const float next=DecodeDepth20e4(code+1u);
    assert(next>guest);
    const float mid=guest+(next-guest)*0.5f;
    assert(EncodeDepth20e4(mid,nearest)==code+(code&1u));
    assert(EncodeDepth20e4(mid,trunc)==code);
  }
}
