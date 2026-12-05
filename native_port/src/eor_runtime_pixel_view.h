#pragma once
#include <array>
#include <cstdint>
namespace hulk::eor::xdk {
// XDK storage may be a one-row 2D allocation while the original shader
// executes a 1D texture fetch (PPToneBloomDOF, Source2Map). Only the
// observed uncompressed, linear, unsigned BGRA base-level layout is
// admitted here. The caller still proves the complete captured pixels,
// shader dimension, allocation owner and actual native image view.
inline constexpr bool IsOriginalRuntime1DRow(const std::array<uint32_t,6>& f) noexcept {
  return (f[0]&1023u)==2u && !(f[0]>>31) &&
      (f[1]&63u)==6u && !(f[1]&(1u<<10)) &&
      ((f[1]>>12)&0x1ffffu)!=0u &&
      (f[2]>>13)==0u && (f[2]&8191u)<4096u &&
      ((f[0]>>22)&511u)*32u>=(f[2]&8191u)+1u &&
      (f[3]&0x7ffffu)==0xc14u && !(f[3]>>28) &&
      !(f[4]&0x3fcu) && ((f[5]>>9)&3u)==1u &&
      !(f[5]&(1u<<11)) && !((f[5]>>12)&0x1ffffu);
}
} // namespace hulk::eor::xdk
