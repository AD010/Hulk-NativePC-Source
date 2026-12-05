#pragma once
#include "eor_packed_vector3.h"
#include <cassert>
#include <cmath>
#include <limits>

inline void TestOriginalPackedVector3() {
  using namespace hulk::eor::vector_codec;
  static_assert(DecodeUnsigned({0,255,1})==Bits3{0u,0x3f800000u,0x3b808081u});
  static_assert(DecodeSigned({0,127,129})==Bits3{0u,0x3f800000u,0xbf800000u});
  static_assert(DecodeSigned({128,255,0})==Bits3{0xbf810204u,0xbc010204u,0u});
  static_assert(Encode({0x3f800000u,0xbf800000u,0x80000000u},true)==Bytes3{127,129,0});
  static_assert(Encode({0x7f800000u,0xff800000u,0x80000000u},false)==Bytes3{255,0,0});
  static_assert(!Encode({0x7fc00000u,0,0},true));
  for(unsigned x=0;x<256;++x){
    const auto byte=static_cast<uint8_t>(x);
    const int signed_value=x>=128u?int(x)-256:int(x);
    const float u=float(x)*std::bit_cast<float>(0x3b808081u);
    const float s=float(signed_value)*std::bit_cast<float>(0x3c010204u);
    assert(DecodeUnsigned({byte,byte,byte})[0]==std::bit_cast<uint32_t>(u));
    assert(DecodeSigned({byte,byte,byte})[0]==std::bit_cast<uint32_t>(s));
  }
  const auto check=[](uint32_t bits,bool sign){
    const float v=std::bit_cast<float>(bits);
    const auto actual=Encode({bits,bits,bits},sign);
    if(std::isnan(v)){assert(!actual);return;}
    const float scale=sign?127.f:255.f;
    const float scaled=v*scale;
    const float clamped=scaled<(sign?-scale:0.f)?(sign?-scale:0.f):scaled>scale?scale:scaled;
    assert(actual && (*actual)[0]==static_cast<uint8_t>(static_cast<int>(clamped)));
  };
  // All quantization thresholds and their adjacent binary32 neighbors.
  for(bool sign:{false,true})for(int i=sign?-127:0;i<=(sign?127:255);++i){
    const float x=float(i)/(sign?127.f:255.f);
    for(float v:{x,std::nextafter(x,-std::numeric_limits<float>::infinity()),
          std::nextafter(x,std::numeric_limits<float>::infinity())})check(std::bit_cast<uint32_t>(v),sign);
  }
  uint32_t rng=0xf0162508u;
  for(unsigned i=0;i<100000;++i){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;check(rng,true);check(rng,false);}
}
