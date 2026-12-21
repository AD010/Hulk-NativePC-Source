#pragma once
// Host-independent raster coordinates. The source adapter supplies these
// values after decoding its own viewport and scissor representation.
#include "eor_native_geometry.h"
#include <array>
#include <cstdint>
#include <optional>

namespace hulk::eor::native {
struct RasterWindow {
  float x=0,y=0,width=0,height=0,min_depth=0,max_depth=1;
  bool scissor_enabled=false;
  std::array<int32_t,4> scissor{};
};
struct HostRasterWindow {
  float x,y,width,height,min_depth,max_depth;
  Rect scissor;
};
// Preserve the viewport transform and clip only fragment coverage. Scissors
// are half-open and mapped at destination pixel centers.
std::optional<HostRasterWindow> MapRasterWindow(
    const RasterWindow& source,Size source_extent,Rect destination) noexcept;
inline bool CoversFullRaster(const RasterWindow& raster,Size source) noexcept {
  if(!source.width || !source.height || raster.x!=0 || raster.y!=0 ||
     double(raster.width)!=double(source.width) ||
     double(raster.height)!=double(source.height))return false;
  return !raster.scissor_enabled ||
      (raster.scissor[0]<=0 && raster.scissor[1]<=0 &&
       int64_t(raster.scissor[2])>=source.width &&
       int64_t(raster.scissor[3])>=source.height);
}
struct HostViewportLimits {
  uint32_t max_width=0,max_height=0;
  float lower=0,upper=0;
};
// Vulkan's viewport conversion uses y+height and a negative height.
inline bool FitsHostViewportLimits(const HostRasterWindow& raster,
    const HostViewportLimits& limits) noexcept {
  const float right=raster.x+raster.width,bottom=raster.y+raster.height;
  return raster.width>0.f && raster.height>0.f &&
      double(raster.width)<=limits.max_width && double(raster.height)<=limits.max_height &&
      limits.lower<=raster.x && limits.lower<=raster.y &&
      right<=limits.upper && bottom<=limits.upper;
}
} // namespace hulk::eor::native
