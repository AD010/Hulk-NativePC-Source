#pragma once
#include <cmath>
#include <cstdint>

namespace hulk::eor::xdk {
// Xenos unsigned 20e4: exponent bias 15; exponent zero is subnormal;
// exponent 15 is finite. This is not IEEE binary24 or D24 UNORM.
// Reference: xenia 95a5c3ee250f, gpu/xenos.cc and draw_util.cc.
// All 24-bit encodings fit exactly in binary32, including after /2.
inline float DecodeDepth20e4(uint32_t bits) noexcept {
  bits &= 0xffffffu;
  const uint32_t exponent=bits>>20u;
  const uint32_t mantissa=bits&0xfffffu;
  return std::ldexp(float(exponent?(0x100000u|mantissa):mantissa),
                    exponent?int(exponent)-35:-34);
}
enum class Depth20e4Rounding { TowardZero, NearestEven };
inline uint32_t EncodeDepth20e4(float depth,Depth20e4Rounding rounding) noexcept {
  if(!(depth>0.f))return 0;
  if(depth>=2.f)return 0xffffffu;
  int power=0;
  std::frexp(double(depth),&power);
  const int exponent=power+14;
  const bool normal=exponent>0;
  const double scaled=std::ldexp(double(depth),normal?35-exponent:34);
  const auto lower=static_cast<uint32_t>(scaled);
  const double remainder=scaled-double(lower);
  const bool increment=rounding==Depth20e4Rounding::NearestEven &&
      (remainder>0.5 || (remainder==0.5 && (lower&1u)));
  const uint32_t encoded=(normal?((uint32_t(exponent)-1u)<<20u):0u)+lower+uint32_t(increment);
  return encoded>0xffffffu?0xffffffu:encoded;
}
// Preserve the complete guest [0,2) depth domain in a host [0,1)
// floating depth attachment. This is a storage transform, not permission
// to skip quantization after fragment depth, or to change stencil bits.
inline float Depth20e4ToHostD32(uint32_t bits) noexcept {
  return DecodeDepth20e4(bits)*0.5f;
}
inline uint32_t HostD32ToDepth20e4(float depth,Depth20e4Rounding rounding) noexcept {
  return EncodeDepth20e4(depth*2.f,rounding);
}
} // namespace hulk::eor::xdk
