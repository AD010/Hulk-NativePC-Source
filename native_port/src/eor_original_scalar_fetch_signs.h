#pragma once
#include <array>
#include <cstdint>

namespace hulk::eor::gpu {
// Xenos fetch dword 0: type[1:0], then independent TextureSign fields
// X[3:2], Y[5:4], Z[7:6], W[9:8]. Return the source-channel PWL mask.
inline constexpr uint8_t OriginalXenosGammaComponentMask(uint32_t fetch_word0) noexcept {
  if ((fetch_word0 & 3u) != 2u) return 0u;
  uint8_t mask = 0u;
  for (unsigned component = 0; component < 4u; ++component) {
    if (((fetch_word0 >> (2u + 2u * component)) & 3u) == 3u)
      mask = static_cast<uint8_t>(mask | (1u << component));
  }
  return mask;
}
// The four two-bit signs are independent of gamma and image storage.
// Xenos format 0x1D (RGBA16_EXPAND) stores binary16, not normalized
// integers; both signed and unsigned views use RGBA16_FLOAT. The USA
// frontend_lightmap_dir Draw uses signs 0x156, swizzle/exp 0xD11.
// Restrict this additional path to the verified 2D archive layout.
inline constexpr bool IsOriginalSignedExpandedFloat2D(
    const std::array<uint32_t,6>& fetch) noexcept {
  return (fetch[0]&1023u)==0x156u && (fetch[1]&63u)==0x1du &&
      !(fetch[1]&(1u<<10)) && (fetch[2]>>26)==0u &&
      (fetch[3]&0x7ffffu)==0xd11u && (fetch[3]>>28)==0u &&
      ((fetch[5]>>9)&3u)==1u;
}
// The caller must independently prove the archive owner's actual native
// RGBA16_FLOAT SRV. Never use this to authorize an integer/SNORM texture,
// an unresolved resource, a runtime image, or a gamma shader variant.
inline constexpr bool OriginalScalarFetchSignsMatch(
    const std::array<uint32_t,6>& fetch,bool gamma_lowered,
    bool verified_archive_fp16_2d) noexcept {
  if(gamma_lowered)return (fetch[0]&1023u)==254u;
  return (fetch[0]&1023u)==2u ||
      (verified_archive_fp16_2d && IsOriginalSignedExpandedFloat2D(fetch));
}
} // namespace hulk::eor::gpu
