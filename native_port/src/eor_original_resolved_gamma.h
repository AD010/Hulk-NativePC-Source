#pragma once
#include <cstdint>

namespace hulk::eor::gpu {
// Xenos color format 1 is stored as PWL-encoded RGBA8 after Resolve.
// A live TFETCH with sign=0xFE requests PWL gamma-to-linear conversion.
// Other Resolve textures remain on the original unsigned sign=0x02 path.
inline constexpr bool OriginalResolvedFetchUsesPwlGamma(
    bool source_is_xenos_gamma,uint32_t fetch0) noexcept {
  return source_is_xenos_gamma && (fetch0&1023u)==254u;
}
inline constexpr bool OriginalResolvedFetchColorSpaceSupported(
    bool source_is_xenos_gamma,uint32_t fetch0) noexcept {
  return (fetch0&1023u)==2u ||
      OriginalResolvedFetchUsesPwlGamma(source_is_xenos_gamma,fetch0);
}
} // namespace hulk::eor::gpu
