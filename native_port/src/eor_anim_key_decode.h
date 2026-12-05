#pragma once
#include "eor_anim_compressed_header.h"
#include <array>
#include <cmath>

namespace hulk::eor::shared_anim {
// USA 826DF430, the signed bit extraction table at 82E309E8
// contains (low mask, sign bit); width zero uses sign bit 1.
inline std::int32_t DecodeSignedAnimationField(std::span<const std::uint32_t> words,
    std::uint32_t position,unsigned width) {
  const auto mask=OriginalAnimationMask(width);
  const auto sign=1u<<(width?width-1u:0u);
  auto value=ReadAnimationStream(words,position,width);
  if(value&sign)value|=~mask;
  return std::bit_cast<std::int32_t>(value);
}
// USA 826DF4A8. Scale already incorporates the header's unsigned
// reciprocal. Use the single rounded fused operation of fmadds.
inline std::array<float,3> DecodeOriginalVectorKey(std::span<const std::uint32_t> words,
    std::uint32_t position,unsigned width,const std::array<float,3>& scale,
    const std::array<float,3>& bias) {
  std::array<float,3> result{};
  for(unsigned i=0;i<3u;++i) {
    const auto value=ReadAnimationStream(words,position,width);position+=width;
    result[i]=std::fma(static_cast<float>(value),scale[i],bias[i]);
  }
  return result;
}
// USA 826E0B08. Internal decoder order is W,X,Y,Z, not the public
// sample ABI. Three signed components and one sign bit. The original
// reconstructs W from the sum in Z,Y,X order, clamps negative radicand
// to +0, then applies the sign (including negative zero).
inline std::array<float,4> DecodeOriginalQuaternionKey(std::span<const std::uint32_t> words,
    std::uint32_t position,unsigned width,float scale) {
  std::array<float,4> result{};
  for(unsigned i=1;i<4u;++i) {
    result[i]=static_cast<float>(DecodeSignedAnimationField(words,position,width))*scale;
    position+=width;
  }
  const auto negative=ReadAnimationStream(words,position,1u)!=0;
  const float zz=result[3]*result[3];
  const float yz=std::fma(result[2],result[2],zz);
  const float sum=std::fma(result[1],result[1],yz);
  const float remaining=1.f-sum;
  const float magnitude=std::sqrt(remaining>0.f?remaining:0.f);
  result[0]=negative?-magnitude:magnitude;
  return result;
}
} // namespace hulk::eor::shared_anim
