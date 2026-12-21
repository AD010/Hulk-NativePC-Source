#include "eor_native_raster.h"
#include <algorithm>
#include <cmath>

namespace hulk::eor::native {
std::optional<HostRasterWindow> MapRasterWindow(
    const RasterWindow& v, Size source_extent, Rect dest) noexcept {
  if (!source_extent.width || !source_extent.height || source_extent.width>16384 || source_extent.height>16384 ||
      !dest.width || !dest.height || uint64_t(dest.left)+dest.width>16384 ||
      uint64_t(dest.top)+dest.height>16384) return std::nullopt;
  // A viewport is a coordinate transform, not a render-target allocation.
  // A viewport can remain larger after changing to a smaller
  // RT. Keep that transform; only the fragment/scissor rectangle clips to
  // the target. Clamping width/height would change projection and UVs.
  if (!std::isfinite(v.x) || !std::isfinite(v.y) ||
      !std::isfinite(v.width) || !std::isfinite(v.height) ||
      !(v.width>=0 && v.height>=0 && v.min_depth>=0 && v.min_depth<=1 &&
        v.max_depth>=0 && v.max_depth<=1))return std::nullopt;
  const double sx=double(dest.width)/source_extent.width, sy=double(dest.height)/source_extent.height;
  const double x=dest.left+v.x*sx,y=dest.top+v.y*sy,w=v.width*sx,h=v.height*sy;
  // Use bounded floating point transforms in the platform-independent
  // planner; actual Vulkan dimensions/bounds are checked against the
  // physical device before submitting ANY part of the original frame.
  constexpr double max_coordinate=2147483647.0;
  if(std::abs(x)>max_coordinate || std::abs(y)>max_coordinate ||
     w>max_coordinate || h>max_coordinate ||
     std::abs(x+w)>max_coordinate || std::abs(y+h)>max_coordinate)return {};
  HostRasterWindow out{float(x),float(y),float(w),float(h),v.min_depth,v.max_depth,{}};
  // Source EoR viewports may have fractional edges (especially 2D text).
  // Truncating x/width separately can clip the left edge of a glyph or
  // lose the final column. Intersect the signed scissor in
  // source space first, then round at the actual PHYSICAL host pixel centres.
  // Intersect with the actual source attachment before applying the
  // signed scissor. A fully off-target viewport has zero coverage,
  // even though its transform is preserved for the original vertex work.
  double x0=std::clamp(double(v.x),0.0,double(source_extent.width));
  double y0=std::clamp(double(v.y),0.0,double(source_extent.height));
  double x1=std::clamp(double(v.x)+v.width,x0,double(source_extent.width));
  double y1=std::clamp(double(v.y)+v.height,y0,double(source_extent.height));
  if (v.scissor_enabled) {
    x0=std::clamp(double(v.scissor[0]),x0,x1);
    y0=std::clamp(double(v.scissor[1]),y0,y1);
    x1=std::clamp(double(v.scissor[2]),x0,x1);
    y1=std::clamp(double(v.scissor[3]),y0,y1);
  }
  const auto edge=[](double original,uint32_t src,uint32_t dst) {
    // First host pixel whose centre falls on or after this source edge.
    // Exact integer edges match the historical round-to-nearest mapping.
    return uint32_t(std::clamp(
        std::ceil(original*double(dst)/src-0.5),0.0,double(dst)));
  };
  const uint32_t left=edge(x0,source_extent.width,dest.width);
  const uint32_t top=edge(y0,source_extent.height,dest.height);
  out.scissor={dest.left+left,dest.top+top,
               edge(x1,source_extent.width,dest.width)-left,
               edge(y1,source_extent.height,dest.height)-top};
  if (v.width==0 || v.height==0) {
    // Vulkan requires nonzero viewport extent. The proven empty scissor
    // still executes the draw and covers zero fragments.
    out.x=float(dest.left); out.y=float(dest.top);
    out.width=float(dest.width); out.height=float(dest.height);
  }
  return out;
}

} // namespace hulk::eor::native
