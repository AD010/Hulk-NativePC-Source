#pragma once
#include <cmath>

namespace hulkpc {
struct FontViewportPlan {
  unsigned x=0, width=0;
  float pixelOffsetX=0;
};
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
