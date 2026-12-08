#pragma once
#include <cstdint>
#include <optional>

namespace hulk::eor::gpu {
// A Resolve copies the source texel lattice without resampling. Derive
// the host destination allocation from its own logical extent and the
// actual source physical lattice. A fractional image extent cannot be
// represented by an exact Vulkan copy, so leave that route unsupported.
struct ColorResolveGrid {
  uint32_t width=0,height=0;
  constexpr bool operator==(const ColorResolveGrid&) const noexcept=default;
};
inline constexpr std::optional<ColorResolveGrid> InheritColorResolveGrid(
    ColorResolveGrid source,ColorResolveGrid physical,ColorResolveGrid destination) noexcept {
  if(!source.width || !source.height || source.width>8192u || source.height>8192u ||
     !destination.width || !destination.height || destination.width>8192u || destination.height>8192u ||
     !physical.width || !physical.height || physical.width>16384u || physical.height>16384u)return {};
  const uint64_t w=uint64_t(destination.width)*physical.width;
  const uint64_t h=uint64_t(destination.height)*physical.height;
  if(w%source.width || h%source.height)return {};
  const uint64_t width=w/source.width,height=h/source.height;
  if(!width || !height || width>16384u || height>16384u)return {};
  return ColorResolveGrid{uint32_t(width),uint32_t(height)};
}
} // namespace hulk::eor::gpu
