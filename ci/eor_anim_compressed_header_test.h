#pragma once
#include "eor_anim_compressed_header.h"
#include <array>
#include <cmath>
#include <cstdlib>

inline void TestOriginalAnimationCompressedHeader() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  const auto word=[](std::span<const std::byte> b,unsigned off){
    std::uint32_t v=0;for(unsigned i=0;i<4u;++i)v=(v<<8u)|std::to_integer<std::uint32_t>(b[off+i]);return v;
  };
  check(OriginalAnimationMask(0)==0 && OriginalAnimationMask(32)==0xffffffffu);
  check(SignedAnimationReciprocal(0)==-1.f && std::isinf(SignedAnimationReciprocal(1)));
  check(SignedAnimationReciprocal(32)==0x1p-31f && UnsignedAnimationReciprocal(32)==0x1p-32f);
  std::array<std::uint32_t,16> stream{};
  // count=2, duration width=3, second width=2, third=0 (means 32).
  stream[0]=2u|(3u<<20u)|(2u<<25u);
  std::array<std::byte,132> vector;vector.fill(std::byte{0xa5});
  InitCompressedAnimationHeader<false>(vector,0x5000,stream,0,0);
  check(word(vector,0)==0x5000 && word(vector,4)==227 && word(vector,12)==0 && word(vector,16)==2);
  check(word(vector,20)==0x0065a5a5u && word(vector,24)==7u && word(vector,28)==0xffffffffu && word(vector,32)==0x82e309f8u);
  check(word(vector,36)==0x03200200u && word(vector,52)==0x3f800000u && word(vector,56)==0xbf800000u);
  check(word(vector,60)==0xa5a5a5a5u);
  std::array<std::byte,124> rotation;rotation.fill(std::byte{0x5a});
  stream[1]=(3u<<3u); // first duration is at bit 35.
  InitCompressedAnimationHeader<true>(rotation,0x5000,stream,0,0);
  check(word(rotation,4)==35 && word(rotation,8)==3 && word(rotation,12)==0x03200200u);
  check(word(rotation,80)==0x5a5a0002u && word(rotation,84)==0x00665a5au);
  check(word(rotation,88)==7 && word(rotation,92)==0x82e30ae8u && word(rotation,96)==0x82e309f8u);
  check(word(rotation,112)==0x30000000u && word(rotation,116)==0x3f800000u && word(rotation,120)==0xbf800000u);
  check(word(rotation,100)==0x5a5a5a5au);
  bool rejected=false;
  try{InitCompressedAnimationHeader<false>(vector,0x5000,std::span<const std::uint32_t>{stream.data(),1},0,0);}catch(const std::out_of_range&){rejected=true;}
  check(rejected);
}
