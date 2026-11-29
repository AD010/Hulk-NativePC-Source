#pragma once
#include <cmath>
#include <cstddef>
#include <cstring>

namespace hulkpc {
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
