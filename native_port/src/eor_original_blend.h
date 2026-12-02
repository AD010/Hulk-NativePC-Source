#pragma once
#include <cstdint>
#include <array>
#include <cmath>
#include <optional>
#include <span>

namespace hulk::eor::xdk {
// Xenos COLOR factors are RGBA vectors; the alpha equation consumes
// only their A component. Canonicalize the four scalar aliases before
// native PSO creation and destination-dependency analysis. Leave all
// RGB fields, operators and unknown encodings unchanged.
inline constexpr uint32_t CanonicalOriginalAlphaBlend(uint32_t word) noexcept {
  const auto scalar=[](uint32_t factor) constexpr noexcept {
    switch(factor) {
      case 4u: return 6u;
      case 5u: return 7u;
      case 8u: return 10u;
      case 9u: return 11u;
      default: return factor;
    }
  };
  constexpr uint32_t mask=(31u<<16u)|(31u<<24u);
  return (word&~mask)|(scalar((word>>16u)&31u)<<16u)|
      (scalar((word>>24u)&31u)<<24u);
}
// Diligent exposes Vulkan CONSTANT_COLOR, not a separate CONSTANT_ALPHA
// blend factor. For RGB equations using only CONSTANT_ALPHA, broadcast A
// into RGB. If a Draw mixes both kinds (including across MRTs), one
// dynamic vector is exact only when the source constants agree.
struct OriginalBlendConstantPlan {
  bool used=false;
  std::array<float,4> values{};
};
inline std::optional<OriginalBlendConstantPlan> PlanOriginalBlendConstants(
    std::span<const uint32_t> words,std::array<float,4> rgba) noexcept {
  bool rgb_color=false,rgb_alpha=false,alpha=false;
  for(uint32_t word:words) {
    const auto rgb_op=(word>>5u)&7u,alpha_op=(word>>21u)&7u;
    // MIN/MAX ignores blend factors in Vulkan and Xenos.
    if(rgb_op!=2u && rgb_op!=3u)
      for(uint32_t factor:{word&31u,(word>>8u)&31u}) {
        rgb_color|=factor==12u || factor==13u;
        rgb_alpha|=factor==14u || factor==15u;
      }
    if(alpha_op!=2u && alpha_op!=3u)
      for(uint32_t factor:{(word>>16u)&31u,(word>>24u)&31u})
        alpha|=factor>=12u && factor<=15u;
  }
  OriginalBlendConstantPlan plan;
  plan.used=rgb_color || rgb_alpha || alpha;
  if(!plan.used)return plan;
  if((rgb_alpha || alpha) && !std::isfinite(rgba[3]))return {};
  if(rgb_color)for(unsigned i=0;i<3;++i)
    if(!std::isfinite(rgba[i]) || (rgb_alpha && rgba[i]!=rgba[3]))return {};
  // Unused components are finite neutral values, not unrelated guest NaNs.
  plan.values={0.f,0.f,0.f,0.f};
  if(rgb_color)for(unsigned i=0;i<3;++i)plan.values[i]=rgba[i];
  else if(rgb_alpha)for(unsigned i=0;i<3;++i)plan.values[i]=rgba[3];
  if(alpha)plan.values[3]=rgba[3];
  return plan;
}
} // namespace hulk::eor::xdk
