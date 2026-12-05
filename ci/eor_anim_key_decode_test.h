#pragma once
#include "eor_anim_key_decode.h"
#include <cstdlib>

inline void TestOriginalAnimationKeyDecode() {
  using namespace hulk::eor::shared_anim;
  const auto check=[](bool ok){if(!ok)std::abort();};
  const std::array<std::uint32_t,6> sign_words{0x80000000u,0xffffffffu,0,0,0,0};
  check(DecodeSignedAnimationField(sign_words,0,0)==0);
  check(DecodeSignedAnimationField(sign_words,0,32)==INT32_MIN);
  check(DecodeSignedAnimationField(sign_words,31,2)==-1);
  check(DecodeSignedAnimationField(sign_words,32,32)==-1);
  const std::array<std::uint32_t,6> vector_words{1u|(2u<<8u)|(3u<<16u),0,0,0,0,0};
  check((DecodeOriginalVectorKey(vector_words,0,8,{2.f,3.f,4.f},{1.f,-1.f,0.f})==std::array<float,3>{3.f,5.f,12.f}));
  const std::array<std::uint32_t,6> identity_words{};
  check((DecodeOriginalQuaternionKey(identity_words,0,8,1.f/127.f)==std::array<float,4>{1.f,0.f,0.f,0.f}));
  const std::array<std::uint32_t,6> negative_words{1u<<24u,0,0,0,0,0};
  check((DecodeOriginalQuaternionKey(negative_words,0,8,1.f/127.f)==std::array<float,4>{-1.f,0.f,0.f,0.f}));
  const std::array<std::uint32_t,6> clamped_words{0x017f7f7fu,0,0,0,0,0};
  const auto clamped=DecodeOriginalQuaternionKey(clamped_words,0,8,1.f/127.f);
  check(std::bit_cast<std::uint32_t>(clamped[0])==0x80000000u);
  check(clamped[1]==1.f && clamped[2]==1.f && clamped[3]==1.f);
}
