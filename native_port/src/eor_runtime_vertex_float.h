#pragma once
#include <bit>
#include <cstdint>

namespace hulk::eor::model {
// The original float vertex fetch is a floating input, not a CPU
// geometry validity test. Expand IEEE binary16 without replacing
// infinity or NaN with another value. No host FP arithmetic is used.
constexpr uint32_t OriginalVertexHalfBits(uint16_t raw) noexcept {
  const uint32_t sign=uint32_t(raw&0x8000u)<<16u;
  const uint32_t exponent=(raw>>10u)&31u;
  uint32_t fraction=raw&1023u;
  if(exponent==31u)return sign|0x7f800000u|(fraction<<13u);
  if(exponent)return sign|((exponent+112u)<<23u)|(fraction<<13u);
  if(!fraction)return sign;
  uint32_t adjusted=113u;
  while(!(fraction&1024u)){fraction<<=1u;--adjusted;}
  return sign|(adjusted<<23u)|((fraction&1023u)<<13u);
}
constexpr bool OriginalVertexFloatFinite(uint32_t bits) noexcept {
  return (bits&0x7f800000u)!=0x7f800000u;
}
} // namespace hulk::eor::model
