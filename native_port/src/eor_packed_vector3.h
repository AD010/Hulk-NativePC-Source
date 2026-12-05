#pragma once
#include <array>
#include <bit>
#include <cstdint>
#include <optional>

namespace hulk::eor::vector_codec {
// Original USA 826C3BC0, 826C3C20, 826C3E90 and 826C3F80.
// These are engine three-byte vector codecs, NOT GPU SNORM vertex fetches.
// Recover binary32 round-to-nearest/even, multiplication, clamp and
// truncation with integer operations, independently of host MXCSR/FTZ.
// No reproduction of original FP status flags or non-default FPSCR modes.
using Bits3=std::array<uint32_t,3>;
using Bytes3=std::array<uint8_t,3>;
namespace detail {
constexpr uint32_t RoundShift(uint64_t value,unsigned shift) noexcept {
  if(!shift)return static_cast<uint32_t>(value);
  const uint64_t half=uint64_t{1}<<(shift-1u);
  const uint64_t rest=value&((half<<1u)-1u);
  const uint64_t kept=value>>shift;
  return static_cast<uint32_t>(kept+(rest>half || (rest==half && (kept&1u))));
}
constexpr uint32_t MultiplyReciprocal(uint32_t magnitude,uint32_t reciprocal) noexcept {
  if(!magnitude)return 0;
  const uint64_t product=uint64_t(magnitude)*((reciprocal&0x007fffffu)|0x00800000u);
  unsigned shift=static_cast<unsigned>(std::bit_width(product))-24u;
  uint32_t rounded=RoundShift(product,shift);
  if(rounded==0x01000000u){rounded>>=1u;++shift;}
  const uint32_t exponent=((reciprocal>>23u)&255u)+shift;
  return (exponent<<23u)|(rounded&0x007fffffu);
}
constexpr uint32_t TruncateScaledMagnitude(uint32_t magnitude,uint32_t scale) noexcept {
  if(magnitude>=0x3f800000u)return scale;
  const unsigned exponent=magnitude>>23u;
  if(!exponent)return 0;
  const uint64_t product=uint64_t((magnitude&0x007fffffu)|0x00800000u)*scale;
  const unsigned shift=static_cast<unsigned>(std::bit_width(product))-24u;
  const uint32_t rounded=RoundShift(product,shift);
  const unsigned down=150u-exponent-shift;
  return down>=32u?0u:rounded>>down;
}
}
constexpr Bits3 DecodeUnsigned(Bytes3 bytes) noexcept {
  Bits3 out{};
  for(unsigned i=0;i<3;++i)out[i]=detail::MultiplyReciprocal(bytes[i],0x3b808081u);
  return out;
}
constexpr Bits3 DecodeSigned(Bytes3 bytes) noexcept {
  Bits3 out{};
  for(unsigned i=0;i<3;++i){
    const uint32_t x=bytes[i];const bool negative=x>=128u;
    out[i]=detail::MultiplyReciprocal(negative?256u-x:x,0x3c010204u)|(negative?0x80000000u:0u);
  }
  return out;
}
// NaN is left to the original conversion/exception handler. Infinities
// saturate to the original bounds; finite signed inputs use [-127,127],
// never -128. Clamp AFTER rounding the single-precision multiplication.
constexpr std::optional<Bytes3> Encode(Bits3 input,bool signed_codec) noexcept {
  Bytes3 out{};
  for(unsigned i=0;i<3;++i){
    const auto bits=input[i],mag=bits&0x7fffffffu;
    if(mag>0x7f800000u)return {};
    const bool negative=(bits>>31u)!=0u;
    if(negative&&!signed_codec){out[i]=0;continue;}
    const uint32_t n=detail::TruncateScaledMagnitude(mag,signed_codec?127u:255u);
    out[i]=static_cast<uint8_t>(negative?0u-n:n);
  }
  return out;
}
} // namespace hulk::eor::vector_codec
