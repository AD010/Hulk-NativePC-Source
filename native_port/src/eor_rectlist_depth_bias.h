#pragma once
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace hulk::eor::xdk {
struct RectDepthBias {
  int32_t constant=0;
  float slope=0.f;
};
// Xenia's nonpolygonal path selects FRONT_SCALE/OFFSET when PA_SU_SC_MODE_CNTL
// bit 13 is set. Xenos slope is expressed per 1/16 pixel. Diligent exposes
// an integer constant bias, so use the reference D3D integer conversion
// (round away from zero), not an unchecked float-to-int cast. Fractional
// native Vulkan bias and float-depth precision are NOT equivalent to this.
inline std::optional<RectDepthBias> DecodeRectDepthBias(uint32_t raster,
    bool d24_unorm,std::optional<uint32_t> scale_word,
    std::optional<uint32_t> offset_word) noexcept {
  if(!(raster&(1u<<13u)))return RectDepthBias{};
  if(!scale_word || !offset_word)return {};
  const float scale=std::bit_cast<float>(*scale_word);
  const float offset=std::bit_cast<float>(*offset_word);
  if(!std::isfinite(scale)||!std::isfinite(offset))return {};
  if(scale==0.f && offset==0.f)return RectDepthBias{};
  if(!d24_unorm)return {};
  const float slope=scale*(1.f/16.f);
  // Diligent converts its integer to a Vulkan float. Keep the integer
  // exactly representable there and reject overflowing source arithmetic.
  const float magnitude=std::ceil(std::abs(offset)*16777215.f);
  if(!std::isfinite(magnitude) || magnitude>16777216.f ||
     (scale!=0.f && slope==0.f))return {};
  return RectDepthBias{static_cast<int32_t>(std::copysign(magnitude,offset)),slope};
}
inline std::optional<float> ScaleRectDepthBiasSlope(float slope,float ratio) noexcept {
  if(!std::isfinite(slope)||!std::isfinite(ratio)||ratio<=0.f)return {};
  const float scaled=slope*ratio;
  if(!std::isfinite(scaled)||(slope!=0.f && scaled==0.f))return {};
  return scaled;
}
} // namespace hulk::eor::xdk
