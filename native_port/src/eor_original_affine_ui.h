#pragma once
#include <array>
#include <cmath>
#include <limits>
#include <optional>
namespace hulk::eor::native {
// Only the audited LightVertex position program uses this affine World
// transform proof. Match the actual row dot products before classifying
// an original pixel-space ViewProj as HUD. Never modify captured vertices.
inline std::optional<std::array<float,4>> OriginalAffineUiPosition(
    const std::array<float,16>& world,const std::array<float,4>& p) noexcept {
  for(float v:world)if(!std::isfinite(v))return {};
  for(float v:p)if(!std::isfinite(v))return {};
  if(p[3]!=1.f || world[12]!=0.f || world[13]!=0.f ||
     world[14]!=0.f || world[15]!=1.f)return {};
  std::array<float,4> result{0,0,0,1};
  for(unsigned row=0;row<3;++row) {
    double dot=0,magnitude=0;
    for(unsigned col=0;col<4;++col) {
      const double term=double(world[row*4+col])*p[col];
      dot+=term;magnitude+=std::abs(term);
    }
    // Reject cancellation that could conceal a floating-point overflow.
    if(!std::isfinite(dot) || magnitude>double((std::numeric_limits<float>::max)()))return {};
    result[row]=static_cast<float>(dot);
  }
  return result;
}
} // namespace hulk::eor::native
