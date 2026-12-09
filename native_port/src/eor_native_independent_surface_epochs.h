#pragma once
#include "eor_original_clear_coverage.h"
#include <cstdint>
#include <optional>

namespace hulk::eor::gpu {
// An inactive texture slot may retain an old XDK surface pointer. The
// native graph imports contents only for actual shader reads. Unknown or
// out-of-range sampling evidence is conservative: check every slot.
template<size_t Slots,class IsAttachment>
bool NativeSampledAttachmentAlias(const std::array<uint32_t,Slots>& objects,
    std::optional<uint32_t> sampled,IsAttachment&& is_attachment) {
  static_assert(Slots>0 && Slots<=16);
  constexpr uint32_t all=(1u<<Slots)-1u;
  const uint32_t mask=sampled && !(*sampled&~all)?*sampled:all;
  for(size_t slot=0;slot<Slots;++slot)
    if((mask&(1u<<slot)) && objects[slot] && is_attachment(objects[slot]))return true;
  return false;
}
// Shared with the final native target planner. NEVER and ALWAYS do not
// read an old depth value; they never prove that the image was written.
inline constexpr bool OriginalDepthReadsPrior(uint32_t control) noexcept {
  const uint32_t compare=(control>>4u)&7u;
  return (control&2u) && compare!=0u && compare!=7u;
}
// Native comparison truth table. A zero read mask reduces both operands
// to zero. With any nonzero mask, only ALWAYS accepts every possible
// stencil/reference pair. This proves color coverage, not stencil writes.
inline constexpr bool NativeStencilComparisonAlwaysPass(uint32_t compare,uint8_t read_mask) noexcept {
  return compare==7u || (!read_mask && (compare==2u || compare==3u || compare==6u));
}
// Bound upper targets with zero channel masks are logical selections,
// not native image writes. The final graph and the independent importer
// use exactly the same negative admission predicate.
inline constexpr bool OriginalUpperColorWritesDisabled(
    uint32_t bound_upper_slots,uint32_t color_mask) noexcept {
  if((bound_upper_slots&~0xeu) || (color_mask&~0xffffu))return false;
  for(uint32_t slot=1;slot<=3;++slot)
    if((bound_upper_slots&(1u<<slot)) && (color_mask&(15u<<(4u*slot))))
      return false;
  return true;
}
// A conservative logical raster interval can prove a dependent read
// without promoting a partially cleared attachment to a fully initialized
// one. The full target planner separately checks the physical viewport
// (including fitted HUD and scaled sample grids) before GPU submission.
inline bool NativeClearRegionAllowsRead(const OriginalClearCoverage& coverage,
    bool ready,std::array<uint32_t,2> size,
    const std::optional<OriginalClearCoverage::Rect>& region) noexcept {
  if(ready)return true;
  if(!region || !size[0] || !size[1] || size[0]>8192u || size[1]>8192u)return false;
  const auto& r=*region;
  if(r[0]<0 || r[1]<0 || r[2]<r[0] || r[3]<r[1] ||
     uint32_t(r[2])>size[0] || uint32_t(r[3])>size[1])return false;
  if(r[0]==r[2] || r[1]==r[3])return true;
  return coverage.Covers(r,size[0],size[1]);
}
class NativeIndependentUpperSelections final {
 public:
  using Extent=std::array<uint32_t,2>;
  using Rect=OriginalClearCoverage::Rect;
  bool Bind(uint32_t slot,uint32_t owner) noexcept {
    if(slot<1u || slot>3u)return false;
    selected_[slot-1u]=owner;
    contents_[slot-1u]={}; // a new binding never inherits old coverage
    return true;
  }
  bool Observe(std::array<uint32_t,3> owners) noexcept {
    for(size_t i=0;i<owners.size();++i)
      if(selected_[i] && *selected_[i]!=owners[i])return false;
    for(size_t i=0;i<owners.size();++i)selected_[i]=owners[i];
    return true;
  }
  // Only explicit ClearF operations establish complete upper-image content.
  // Draw writes cannot establish coverage, even with a full channel mask.
  bool Clear(uint32_t slot,std::optional<Rect> rect,Extent size) {
    if(slot<1u || slot>3u || !selected_[slot-1u].value_or(0u) ||
       !size[0] || !size[1] || size[0]>8192u || size[1]>8192u)return false;
    auto& state=contents_[slot-1u];
    if((state.size[0] && state.size!=size) ||
       (rect && ((*rect)[0]<0 || (*rect)[1]<0 || (*rect)[2]<=(*rect)[0] ||
                 (*rect)[3]<=(*rect)[1] || uint32_t((*rect)[2])>size[0] ||
                 uint32_t((*rect)[3])>size[1])))return false;
    state.size=size;
    if(!state.ready && (!rect || state.coverage.Add(*rect,size[0],size[1]))) {
      state.ready=true;state.coverage={};
    }
    return true;
  }
  bool Resolve(uint32_t slot,uint32_t owner,Extent size) const noexcept {
    if(slot<1u || slot>3u || !owner || selected_[slot-1u]!=owner)return false;
    const auto& state=contents_[slot-1u];
    return state.ready && state.size==size;
  }
  // Resolve only reads its actual source rectangle. A partial native
  // clear can prove that rectangle without importing the untouched EDRAM
  // texels. Never transfer readiness to another owner or extent.
  bool ResolveRegion(uint32_t slot,uint32_t owner,Extent size,Rect rect) const noexcept {
    if(slot<1u || slot>3u || !owner || selected_[slot-1u]!=owner)return false;
    const auto& state=contents_[slot-1u];
    if(state.size!=size || !size[0] || !size[1] ||
       rect[0]<0 || rect[1]<0 || rect[2]<=rect[0] || rect[3]<=rect[1] ||
       uint32_t(rect[2])>size[0] || uint32_t(rect[3])>size[1])return false;
    return state.ready || state.coverage.Covers(rect,size[0],size[1]);
  }
  bool ReadyForOpenPrefix() const noexcept {
    for(const auto& state:contents_)if(state.size[0] && !state.ready)return false;
    return true;
  }
  bool Draw(std::optional<uint32_t> mask,
            const std::array<Extent,3>& extents={},uint32_t read_slots=0xeu,
            std::optional<Rect> region=std::nullopt) const noexcept {
    uint32_t bound=0;
    for(size_t i=0;i<selected_.size();++i) {
      if(!selected_[i])return false;
      if(*selected_[i])bound|=1u<<uint32_t(i+1u);
    }
    if(!bound)return true;
    if(!mask || (*mask&~0xffffu) || (read_slots&~0xeu))return false;
    if(OriginalUpperColorWritesDisabled(bound,*mask))return true;
    for(uint32_t slot=1;slot<=3;++slot)
      if((bound&(1u<<slot)) && (*mask&(15u<<(4u*slot)))) {
        const auto& state=contents_[slot-1u];
        if(state.size[0] && state.size!=extents[slot-1u])return false;
        if((read_slots&(1u<<slot)) &&
           !NativeClearRegionAllowsRead(state.coverage,state.ready && state.size==extents[slot-1u],
                                        extents[slot-1u],region))return false;
      }
    return true;
  }
 private:
  struct Content {Extent size{};OriginalClearCoverage coverage;bool ready=false;};
  std::array<std::optional<uint32_t>,3> selected_{};
  std::array<Content,3> contents_{};
};
// Logical native content epochs. A binding change starts an uninitialized
// lifetime even if the original wrapper happens to reuse an address.
// No source memory placement or hardware storage dimensions participate.
class NativeIndependentSurfaceEpochs final {
 public:
  using Rect=OriginalClearCoverage::Rect;
  using Extent=std::array<uint32_t,2>;
  void BindColor(uint32_t owner) noexcept {
    color_=owner;color_known_=true;color_ready_=false;color_size_={};color_clear_={};partial_pending_&=~1u;
  }
  void BindDepth(uint32_t owner) noexcept {
    depth_=owner;depth_known_=true;depth_ready_=stencil_ready_=false;
    depth_size_={};depth_clear_={};stencil_clear_={};partial_pending_&=~0x30u;
  }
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
    partial_pending_&=~flags;
    return true;
  }
  // A succession of source-authenticated ClearF rectangles can initialize
  // an image without ever inheriting its console backing. Only the union
  // of the selected aspect's actual texels is credited, never its bounds.
  // The caller must separately validate the clear value and selected owner.
  bool ClearRegion(uint32_t flags,std::optional<Rect> rect,Extent color,Extent depth) {
    if(!flags || (flags&~0x31u) ||
       ((flags&1u) && (!color_known_ || !color_ || !ValidRegion(rect,color,color_size_))) ||
       ((flags&0x30u) && (!depth_known_ || !depth_ || !ValidRegion(rect,depth,depth_size_))))return false;
    // Validate ALL selected aspects before crediting any of them.
    if(flags&1u) {
      color_size_=color;
      Credit(color_clear_,color_ready_,rect,color);
      UpdatePending(1u,color_ready_);
    }
    if(flags&0x30u) {
      depth_size_=depth;
      if(flags&0x10u) {Credit(depth_clear_,depth_ready_,rect,depth);UpdatePending(0x10u,depth_ready_);}
      if(flags&0x20u) {Credit(stencil_clear_,stencil_ready_,rect,depth);UpdatePending(0x20u,stencil_ready_);}
    }
    return true;
  }
  // A full raster overwrite is a content producer only after the caller
  // authenticates the same frame/Draw, shader and complete raster coverage.
  // Unlike a generic Draw, this initializes RT0 without inherited contents.
  bool CreditFullColorOverwrite(Extent color) {
    return ClearRegion(1u,std::nullopt,color,{});
  }
  // An extent change without a real rebind cannot carry coverage to the
  // new image. Ignore an unconsumed depth attachment as in DrawWithTests.
  bool MatchesClearExtents(Extent color,Extent depth,bool consume_color,bool consume_depth) const noexcept {
    return (!consume_color || !color_size_[0] || color_size_==color) &&
        (!consume_depth || !depth_size_[0] || depth_size_==depth);
  }
  // An open GPU prefix must not commit a still-partial clear lifetime.
  // Keep buffering until its union is full or an explicit rebind retires it.
  bool ReadyForOpenPrefix() const noexcept {return !partial_pending_;}
  bool Draw() const noexcept {
    return color_known_ && depth_known_ && (color_ || depth_) &&
        (!color_ || color_ready_) &&
        (!depth_ || (depth_ready_ && stencil_ready_));
  }
  // RB_DEPTHCONTROL bit 1 enables depth and bit 0 enables stencil.
  // Only nonconstant depth comparisons read prior depth contents.
  // Keep stencil conservative, and never credit Draw as a full clear.
  // An independently proved source-only color operation needs no prior
  // color contents, but cannot authorize a subsequent Resolve.
  // The target graph still independently validates all Draw reads/writes.
  // Use explicit dependencies from the same validated fixed-function
  // state as the final native graph. Enabled tests still require a real
  // depth/stencil attachment even when their operations read nothing.
  bool DrawWithDependencies(uint32_t control,bool reads_color,bool reads_depth,
                            bool reads_stencil,std::optional<Rect> region=std::nullopt,
                            Extent color={},Extent depth={}) const noexcept {
    return color_known_ && depth_known_ && (color_ || depth_) &&
        (!color_ || !reads_color || NativeClearRegionAllowsRead(color_clear_,color_ready_,color,region)) &&
        (!(control&3u) || depth_) &&
        (!(control&2u) || !reads_depth || NativeClearRegionAllowsRead(depth_clear_,depth_ready_,depth,region)) &&
        (!(control&1u) || !reads_stencil || NativeClearRegionAllowsRead(stencil_clear_,stencil_ready_,depth,region));
  }
  bool DrawWithTests(uint32_t control,bool reads_color=true) const noexcept {
    return DrawWithDependencies(control,reads_color,OriginalDepthReadsPrior(control),(control&1u)!=0u);
  }
  bool Resolve(uint32_t selector) const noexcept {
    if(selector==0u)return color_known_ && color_ && color_ready_;
    // Selector 4 is exposed by the native graph only as a depth SRV.
    // Uninitialized stencil is not authorized for a subsequent test.
    if(selector==4u)return depth_known_ && depth_ && depth_ready_;
    return false;
  }
  // Partial source coverage never marks the complete image initialized.
  // Selector 4 copies only depth, not stencil. Keep full Draw and later
  // Resolve admission unchanged for all other texels.
  bool ResolveRegion(uint32_t selector,Extent size,Rect rect) const noexcept {
    if(selector==0u) {
      if(!color_known_ || !color_ || !ValidRegion(rect,size,color_size_))return false;
      return color_ready_ || color_clear_.Covers(rect,size[0],size[1]);
    }
    if(selector==4u) {
      if(!depth_known_ || !depth_ || !ValidRegion(rect,size,depth_size_))return false;
      return depth_ready_ || depth_clear_.Covers(rect,size[0],size[1]);
    }
    return false;
  }
  uint32_t Color() const noexcept {return color_;}
  uint32_t Depth() const noexcept {return depth_;}
 private:
  static bool ValidRegion(const std::optional<Rect>& rect,Extent size,Extent prior) noexcept {
    if(!size[0] || !size[1] || size[0]>8192u || size[1]>8192u ||
       (prior[0] && prior!=size))return false;
    return !rect || ((*rect)[0]>=0 && (*rect)[1]>=0 && (*rect)[2]>(*rect)[0] &&
        (*rect)[3]>(*rect)[1] && uint32_t((*rect)[2])<=size[0] && uint32_t((*rect)[3])<=size[1]);
  }
  static void Credit(OriginalClearCoverage& coverage,bool& ready,const std::optional<Rect>& rect,Extent size) {
    if(ready)return;
    if(!rect || coverage.Add(*rect,size[0],size[1])) {ready=true;coverage={};}
  }
  void UpdatePending(uint32_t aspect,bool ready) noexcept {
    if(ready)partial_pending_&=~aspect;else partial_pending_|=aspect;
  }
  uint32_t partial_pending_=0;
  Extent color_size_{},depth_size_{};
  OriginalClearCoverage color_clear_,depth_clear_,stencil_clear_;
  uint32_t color_=0,depth_=0;
  bool color_known_=false,depth_known_=false;
  bool color_ready_=false,depth_ready_=false,stencil_ready_=false;
};
} // namespace hulk::eor::gpu
