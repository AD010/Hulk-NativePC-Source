#pragma once
#include <bit>
#include <cmath>
#include <cstdint>
#include <optional>

namespace hulk::eor::xdk {
struct RectDepthBias {
  float constant=0.f;
  float slope=0.f;
};
// Xenia's nonpolygonal path selects FRONT_SCALE/OFFSET when PA_SU_SC_MODE_CNTL
// bit 13 is set. Xenos slope is expressed per 1/16 pixel. Preserve the
// original absolute floating-point offset for Vulkan FLOAT_EXT representation.
// This does not authorize the different D24FS8 depth encoding.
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
  // Preserve the existing supported offset domain rather than silently
  // expanding admission to unverified extreme guest depth values.
  if(std::abs(offset)>1.f || (scale!=0.f && slope==0.f))return {};
  return RectDepthBias{offset,slope};
}
inline std::optional<float> ScaleRectDepthBiasSlope(float slope,float ratio) noexcept {
  if(!std::isfinite(slope)||!std::isfinite(ratio)||ratio<=0.f)return {};
  const float scaled=slope*ratio;
  if(!std::isfinite(scaled)||(slope!=0.f && scaled==0.f))return {};
  return scaled;
}
} // namespace hulk::eor::xdk
