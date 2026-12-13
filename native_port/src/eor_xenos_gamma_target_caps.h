#pragma once
#include <cstdint>

namespace hulk::eor::gpu {

// Vulkan capabilities for the linear working image used by Xenos
// k_8_8_8_8_GAMMA render targets. The values are populated from the
// selected physical device, not inferred from texture creation success.
struct XenosGammaTargetCapabilities {
  bool color_attachment=false;
  bool color_attachment_blend=false;
  bool sampled_image=false;
  bool required_image_usage=false;
  uint32_t sample_counts=0;
};

constexpr bool SupportsXenosGammaTarget(
    const XenosGammaTargetCapabilities& caps,uint32_t samples) noexcept {
  return (samples==1u || samples==2u || samples==4u || samples==8u) &&
      caps.color_attachment && caps.color_attachment_blend &&
      caps.sampled_image && caps.required_image_usage &&
      (caps.sample_counts & samples)!=0u;
}

} // namespace hulk::eor::gpu
