#pragma once
#include <cstdint>

namespace hulk::eor::gpu {
// Logical native content epochs. A binding change starts an uninitialized
// lifetime even if the original wrapper happens to reuse an address.
// No source memory placement or hardware storage dimensions participate.
class NativeIndependentSurfaceEpochs final {
 public:
  void BindColor(uint32_t owner) noexcept {color_=owner;color_known_=true;color_ready_=false;}
  void BindDepth(uint32_t owner) noexcept {depth_=owner;depth_known_=true;depth_ready_=stencil_ready_=false;}
  bool Observe(uint32_t color,uint32_t depth) noexcept {
    if((color_known_ && color_!=color) || (depth_known_ && depth_!=depth) ||
       (color && color==depth))return false;
    if(!color_known_)BindColor(color);
    if(!depth_known_)BindDepth(depth);
    return true;
  }
  // Caller must prove the selected clear covers the whole logical image.
  bool FullClear(uint32_t flags) noexcept {
    if(!flags || (flags&~0x31u) ||
       ((flags&1u) && (!color_known_ || !color_)) ||
       ((flags&0x30u) && (!depth_known_ || !depth_)))return false;
    if(flags&1u)color_ready_=true;
    if(flags&0x10u)depth_ready_=true;
    if(flags&0x20u)stencil_ready_=true;
    return true;
  }
  bool Draw() const noexcept {
    return color_known_ && depth_known_ && (color_ || depth_) &&
        (!color_ || color_ready_) &&
        (!depth_ || (depth_ready_ && stencil_ready_));
  }
  // RB_DEPTHCONTROL bit 1 enables depth and bit 0 enables stencil.
  // Conservatively require full initialization of each enabled aspect;
  // disabled tests cannot introduce a dependency on EDRAM contents.
  // The target graph still independently validates all Draw reads/writes.
  bool DrawWithTests(uint32_t control) const noexcept {
    return color_known_ && depth_known_ && (color_ || depth_) &&
        (!color_ || color_ready_) &&
        (!(control&2u) || (depth_ && depth_ready_)) &&
        (!(control&1u) || (depth_ && stencil_ready_));
  }
  bool Resolve(uint32_t selector) const noexcept {
    if(selector==0u)return color_known_ && color_ && color_ready_;
    // Selector 4 is exposed by the native graph only as a depth SRV.
    // Uninitialized stencil is not authorized for a subsequent test.
    if(selector==4u)return depth_known_ && depth_ && depth_ready_;
    return false;
  }
  uint32_t Color() const noexcept {return color_;}
  uint32_t Depth() const noexcept {return depth_;}
 private:
  uint32_t color_=0,depth_=0;
  bool color_known_=false,depth_known_=false;
  bool color_ready_=false,depth_ready_=false,stencil_ready_=false;
};
} // namespace hulk::eor::gpu
