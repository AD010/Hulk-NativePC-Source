#pragma once
#include <cstdint>
#include <cstddef>
#include <array>
#include <cmath>
#include <optional>
#include <span>

namespace hulk::eor::xdk {
// Xenos COLOR factors are RGBA vectors; the alpha equation consumes
// only their A component. SRC_ALPHA_SATURATE is (f,f,f,1).
// Canonicalize scalar aliases before native PSO creation and destination
// dependency analysis. Preserve RGB fields, operators and unknown encodings.
inline constexpr uint32_t CanonicalOriginalAlphaBlend(uint32_t word) noexcept {
  const auto scalar=[](uint32_t factor) constexpr noexcept {
    switch(factor) {
      case 4u: return 6u;
      case 5u: return 7u;
      case 8u: return 10u;
      case 9u: return 11u;
      case 16u: return 1u;
      default: return factor;
    }
  };
  constexpr uint32_t mask=(31u<<16u)|(31u<<24u);
  return (word&~mask)|(scalar((word>>16u)&31u)<<16u)|
      (scalar((word>>24u)&31u)<<24u);
}
// Diligent exposes Vulkan CONSTANT_COLOR, not a separate CONSTANT_ALPHA
// blend factor. For RGB equations using only CONSTANT_ALPHA, broadcast A
// into RGB. Different MRTs can share one dynamic vector if their
// written channel constraints agree. Masked-off channels impose no
// constraints, even if the guest retains nonfinite blend constants.
struct OriginalBlendConstantPlan {
  bool used=false;
  std::array<float,4> values{};
};
inline std::optional<OriginalBlendConstantPlan> PlanOriginalBlendConstants(
    std::span<const uint32_t> words,std::array<float,4> rgba,
    std::span<const uint32_t> masks={}) noexcept {
  if(!masks.empty() && masks.size()!=words.size())return {};
  uint32_t rgb_color=0,rgb_alpha=0;
  bool alpha=false;
  for(std::size_t i=0;i<words.size();++i) {
    const auto word=words[i];
    const auto mask=masks.empty()?15u:masks[i];
    if(mask&~15u)return {};
    const auto rgb_op=(word>>5u)&7u,alpha_op=(word>>21u)&7u;
    // MIN/MAX ignores blend factors in Vulkan and Xenos.
    if(rgb_op!=2u && rgb_op!=3u)
      for(uint32_t factor:{word&31u,(word>>8u)&31u}) {
        if(factor==12u || factor==13u)rgb_color|=mask&7u;
        if(factor==14u || factor==15u)rgb_alpha|=mask&7u;
      }
    if((mask&8u) && alpha_op!=2u && alpha_op!=3u)
      for(uint32_t factor:{(word>>16u)&31u,(word>>24u)&31u})
        alpha|=factor>=12u && factor<=15u;
  }
  OriginalBlendConstantPlan plan;
  plan.used=rgb_color || rgb_alpha || alpha;
  if(!plan.used)return plan;
  if((rgb_alpha || alpha) && !std::isfinite(rgba[3]))return {};
  for(unsigned i=0;i<3;++i) {
    const auto bit=1u<<i;
    if(rgb_color&bit) {
      if(!std::isfinite(rgba[i]) || ((rgb_alpha&bit) && rgba[i]!=rgba[3]))return {};
      plan.values[i]=rgba[i];
    } else if(rgb_alpha&bit)plan.values[i]=rgba[3];
  }
  if(alpha)plan.values[3]=rgba[3];
  return plan;
}
} // namespace hulk::eor::xdk
