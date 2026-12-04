#pragma once
#include <cstdint>

namespace hulk::eor::xdk {
// Raw Xbox XDK / Xenos draw initiator values, NOT desktop D3DPRIMITIVETYPE.
// The original USA DrawVertices 0x8288df30 forwards r4 to the packet.
inline constexpr uint32_t kOriginalTriangleFan=5u;
inline constexpr uint32_t kOriginalTriangleStrip=6u;

inline constexpr uint32_t OriginalTriangleFanVertex(
    uint32_t triangle,uint32_t corner) noexcept {
  return corner==0u ? 0u : triangle+corner;
}
inline constexpr uint32_t OriginalTriangleStripVertex(
    uint32_t triangle,uint32_t corner) noexcept {
  // Keep consistent face orientation when expanding alternating strip triangles.
  return triangle+(corner<2u ? corner^(triangle&1u) : corner);
}
} // namespace hulk::eor::xdk
