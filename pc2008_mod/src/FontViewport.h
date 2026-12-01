#pragma once
#include <cmath>
#include <cstdint>

namespace hulkpc {
struct FontViewportPlan {
  unsigned x=0, width=0;
  float pixelOffsetX=0;
};
// A full-target scissor is equivalent to disabled clipping for a centered
// font viewport. Partial scissors belong to the engine's own UI layout.
inline bool AllowsFontViewport(bool scissorEnabled, int32_t left,int32_t top,
                               int32_t right,int32_t bottom,
                               unsigned width,unsigned height) noexcept {
  if(!width||!height||width>16384||height>16384)return false;
  return !scissorEnabled || (left==0 && top==0 &&
      right==static_cast<int32_t>(width) && bottom==static_cast<int32_t>(height));
}
// Exact original Font VS maps normalized X to clip X, then adds c0.x*w.
// A smaller viewport must preserve the original pixel offset in pixels.
inline bool PlanFontViewport(unsigned width,unsigned height,float pixelOffsetX,
                             FontViewportPlan& out) noexcept {
  if(!width||!height||width>16384||height>16384||!std::isfinite(pixelOffsetX)||
     std::abs(double(pixelOffsetX))*width>2.0)return false;
  const unsigned canvas=(height*4u+1u)/3u;
  if(canvas>=width||width-canvas<2)return false;
  out.x=(width-canvas)/2;
  out.width=canvas;
  out.pixelOffsetX=float(double(pixelOffsetX)*width/canvas);
  return true;
}
}
