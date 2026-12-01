#pragma once
#include <cmath>
#include <cstddef>
#include <cstring>
#include <cstdint>

namespace hulkpc {
// Bound index scanning to the same budget as the copied HUD vertices.
// memcpy handles unaligned UP index buffers without undefined behavior.
inline bool HudIndicesInRange(const void* indices, std::size_t count,
                             unsigned indexBytes, unsigned vertices) noexcept {
  if (!indices || !count || count > 49152 || !vertices || vertices > 16384 ||
      (indexBytes != 2 && indexBytes != 4)) return false;
  const auto* p = static_cast<const unsigned char*>(indices);
  for (std::size_t i = 0; i < count; ++i) {
    std::uint32_t value;
    if (indexBytes == 2) {
      std::uint16_t index16;
      std::memcpy(&index16, p + i * 2, 2);
      value = index16;
    } else {
      std::memcpy(&value, p + i * 4, 4);
    }
    if (value >= vertices) return false;
  }
  return true;
}
// Pre-transformed XYZRHW vertices use pixel coordinates (including -0.5).
// Center the original 4:3 canvas without scaling text, icons or UVs.
// Reject geometry outside the source canvas instead of moving a full-width
// postprocess or guessing how a shader-generated HUD should be positioned.
inline bool CenterHudVertices(void* bytes, std::size_t count, std::size_t stride,
                              unsigned width, unsigned height) noexcept {
  if (!bytes || !count || count > 16384 || stride < 16 || stride > 256 ||
      !width || !height || width > 16384 || height > 16384) return false;
  const double logicalWidth = double(height) * 4.0 / 3.0;
  const double offset = (double(width) - logicalWidth) * 0.5;
  if (offset < 1.0) return false;
  auto* p = static_cast<unsigned char*>(bytes);
  for (std::size_t i = 0; i < count; ++i) {
    float v[4];
    std::memcpy(v, p + i * stride, sizeof(v));
    if (!std::isfinite(v[0]) || !std::isfinite(v[1]) ||
        !std::isfinite(v[2]) || !std::isfinite(v[3]) ||
        v[0] < -0.5 || v[0] > logicalWidth + 0.5 ||
        v[1] < -0.5 || v[1] > double(height) + 0.5 ||
        v[2] < 0.0f || v[2] > 1.0f || v[3] <= 0.0f) return false;
  }
  for (std::size_t i = 0; i < count; ++i) {
    float x;
    std::memcpy(&x, p + i * stride, sizeof(x));
    x = float(double(x) + offset);
    std::memcpy(p + i * stride, &x, sizeof(x));
  }
  return true;
}
}
