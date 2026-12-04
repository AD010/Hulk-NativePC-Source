#pragma once
#include "../native_port/src/eor_rectlist_depth_bias.h"
#include <cassert>
#include <limits>

inline void TestRectDepthBias() {
  using namespace hulk::eor::xdk;
  const auto word=[](float f){return std::bit_cast<uint32_t>(f);};
  constexpr uint32_t enabled=1u<<13u;
  assert(DecodeRectDepthBias(0,false,{},{})->constant==0);
  assert(!DecodeRectDepthBias(enabled,true,{},word(0.f)));
  assert(!DecodeRectDepthBias(enabled,true,word(0.f),{}));
  assert(DecodeRectDepthBias(enabled,false,word(-0.f),word(0.f))->slope==0.f);
  assert(!DecodeRectDepthBias(enabled,false,word(1.f),word(0.f)));
  assert(!DecodeRectDepthBias(enabled,false,word(0.f),word(0.1f)));
  for(int i=-4096;i<=4096;++i) {
    const float offset=float(i)/16777215.f;
    const auto result=DecodeRectDepthBias(enabled,true,word(float(i)*16.f),word(offset));
    assert(result && std::bit_cast<uint32_t>(result->constant)==word(offset) && result->slope==float(i));
    assert(ScaleRectDepthBiasSlope(result->slope,2.f)==float(i)*2.f);
  }
  for(float sign:{-1.f,1.f}) {
    const auto result=DecodeRectDepthBias(enabled,true,word(sign*0.5f),word(sign*0.25f/16777215.f));
    assert(result && std::bit_cast<uint32_t>(result->constant)==word(sign*0.25f/16777215.f) && result->slope==sign/32.f);
    assert(ScaleRectDepthBiasSlope(result->slope,1.25f)==sign*1.25f/32.f);
  }
  const float inf=std::numeric_limits<float>::infinity();
  const float nan=std::numeric_limits<float>::quiet_NaN();
  const float max=std::numeric_limits<float>::max();
  for(float bad:{inf,-inf,nan,max}) {
    assert(!DecodeRectDepthBias(enabled,true,word(0.f),word(bad)));
    assert(!ScaleRectDepthBiasSlope(max,bad));
  }
  assert(!DecodeRectDepthBias(enabled,true,word(nan),word(0.f)));
  assert(!ScaleRectDepthBiasSlope(1.f,0.f));
  assert(!ScaleRectDepthBiasSlope(1.f,-1.f));
  assert(!ScaleRectDepthBiasSlope(max,2.f));
}
