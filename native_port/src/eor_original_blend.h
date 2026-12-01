#pragma once
#include <cstdint>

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
} // namespace hulk::eor::xdk
