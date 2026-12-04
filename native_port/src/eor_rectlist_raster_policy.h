#pragma once
#include <cstdint>
namespace hulk::eor::xdk {
// Reference nonpolygonal policy, Xenia 95a5c3ee250f draw_util.h/.cc.
// On a real Xenos RECTLIST the polygonal classification is not yet
// independently verified. Do not apply this to ordinary triangles.
// Retain the provoking bit, viewport/scissor/MSAA and perspective control.
// Parallel offset (bit 13) remains active and must be handled separately.
inline constexpr uint32_t ReferenceRectRasterWord(uint32_t source) noexcept {
  constexpr uint32_t polygonal_only=3u | (3u<<3u) | (7u<<5u) |
      (7u<<8u) | (3u<<11u);
  return source&~polygonal_only;
}
// Nonpolygonal primitives use the front stencil operations and masks.
inline constexpr uint32_t ReferenceRectDepthWord(uint32_t source) noexcept {
  return source&~(1u<<7u);
}
inline constexpr bool RectPerspectiveDisabled(uint32_t source) noexcept {
  return (source&(1u<<20u))!=0u;
}
inline constexpr uint32_t RectFlatSource(uint32_t source) noexcept {
  return (source&(1u<<19u))?2u:1u;
}
} // namespace hulk::eor::xdk
