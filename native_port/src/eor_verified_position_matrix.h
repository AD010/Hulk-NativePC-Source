#pragma once
// Source-verified position transform for USA EmissiveTranslucent,
// ForwardLightmap / LightVertex (AB492D2F pass 1). The original VS uses
// c7..c10 for World and c11..c14 as the four clip output dot products.
// Only the position output consumes the latter registers. The translated
// native half-pixel vector is zero. No original shader bytes are embedded.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
namespace hulk::eor::aot {
inline bool VerifiedEmissivePositionProgram(const std::array<uint8_t,32>& source,
    std::span<const uint32_t> words) noexcept {
  constexpr std::array<uint8_t,32> expected{0x3b,0x54,0x1a,0xe2,0x24,0x5f,0x24,0xce,
      0xcc,0x12,0x70,0x24,0x95,0x21,0xaf,0x0d,0x47,0x01,0xd6,0x63,0xf3,0xdd,0x05,0xbf,
      0x4e,0x79,0xb2,0xd5,0x50,0xe5,0x66,0x1f};
  if(source!=expected || words.size()!=882u)return false;
  // Independent fingerprint of the exact audited translated module.
  // A regenerated module must be re-audited before using this exception.
  uint64_t fingerprint=14695981039346656037ull;
  for(const auto word:words)for(unsigned shift=0;shift<32;shift+=8)
    fingerprint=(fingerprint^((word>>shift)&255u))*1099511628211ull;
  return fingerprint==0xd42ca9bf71a1d61full;
}
// A clip-space output matrix need not have rigid-camera normalization:
// orthographic, off-axis and homogeneously scaled projections are valid.
// Require four finite independent rows; never accept an uninitialized,
// singular or numerically degenerate captured matrix. Row normalization
// keeps this validation independent of uniform homogeneous scale.
inline bool UsableVerifiedPositionMatrix(const std::array<float,16>& matrix) noexcept {
  std::array<std::array<double,4>,4> a{};
  for(unsigned r=0;r<4;++r) {
    double scale=0;
    for(unsigned c=0;c<4;++c) {
      const double v=matrix[4*r+c];
      if(!std::isfinite(v))return false;
      a[r][c]=v;scale=(std::max)(scale,std::abs(v));
    }
    if(!(scale>0))return false;
    for(auto& v:a[r])v/=scale;
  }
  for(unsigned c=0;c<4;++c) {
    unsigned pivot=c;
    for(unsigned r=c+1;r<4;++r)
      if(std::abs(a[r][c])>std::abs(a[pivot][c]))pivot=r;
    if(std::abs(a[pivot][c])<1e-10)return false;
    std::swap(a[c],a[pivot]);
    for(unsigned r=c+1;r<4;++r) {
      const double factor=a[r][c]/a[c][c];
      for(unsigned k=c;k<4;++k)a[r][k]-=factor*a[c][k];
    }
  }
  return true;
}
} // namespace hulk::eor::aot
