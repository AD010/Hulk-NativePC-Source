#pragma once
#include "eor_original_resolve_region.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstddef>
#include <span>
#include <vector>

namespace hulk::eor::gpu {
// Exact half-open texel coverage, independent of color/depth/stencil values.
// Adjacent source edges share the same native texel-edge map; complete
// source coverage consequently covers the mapped native image as well.
// Never infer initialization from bounding boxes or summed areas.
class OriginalClearCoverage {
 public:
  using Rect=std::array<int32_t,4>;
  bool Add(Rect r,uint32_t width,uint32_t height) {
    if(!width || !height || width>8192u || height>8192u ||
       r[0]<0 || r[1]<0 || r[2]<=r[0] || r[3]<=r[1] ||
       uint32_t(r[2])>width || uint32_t(r[3])>height)return false;
    if(width_!=width || height_!=height) {
      rectangles_.clear();width_=width;height_=height;complete_=false;
    }
    if(complete_)return true;
    if(r==Rect{0,0,int32_t(width),int32_t(height)}) {
      complete_=true;rectangles_.clear();return true;
    }
    // Repeated writes to an already covered tile must not consume the
    // bounded rectangle ledger. Merge only exact rectangular unions:
    // containment or overlapping/adjacent strips with the same span.
    // An L-shaped union must never be replaced by its bounding box.
    const auto contains=[](const Rect& a,const Rect& b) {
      return a[0]<=b[0] && a[1]<=b[1] && a[2]>=b[2] && a[3]>=b[3];
    };
    for(size_t i=0;i<rectangles_.size();) {
      const auto a=rectangles_[i];
      if(contains(a,r))return false; // existing coverage is unchanged
      const bool horizontal=a[1]==r[1] && a[3]==r[3] && a[0]<=r[2] && r[0]<=a[2];
      const bool vertical=a[0]==r[0] && a[2]==r[2] && a[1]<=r[3] && r[1]<=a[3];
      if(contains(r,a) || horizontal || vertical) {
        r={std::min(r[0],a[0]),std::min(r[1],a[1]),
           std::max(r[2],a[2]),std::max(r[3],a[3])};
        rectangles_.erase(rectangles_.begin()+static_cast<std::ptrdiff_t>(i));
        i=0; // the enlarged rectangle can now merge with an earlier tile
      } else ++i;
    }
    // Limit worst-case planner work after removing redundant regions.
    // A later original full clear can still establish initialization.
    if(rectangles_.size()>=kMaxRectangles)return false;
    rectangles_.push_back(r);
    if(!Covers(Rect{0,0,int32_t(width),int32_t(height)},width,height))return false;
    complete_=true;rectangles_.clear();return true;
  }
  // Prove coverage of the region actually consumed, not its bounding box
  // or the entire allocation. Dimensions must match the original owner.
  bool Covers(Rect r,uint32_t width,uint32_t height) const noexcept {
    if(width!=width_ || height!=height_ || !ValidQuery(r,width,height))return false;
    return complete_ || CoversRectangles(r,rectangles_);
  }
  // Map actual recorded Clear rectangles onto the same physical
  // texel-centre lattice as the Vulkan Clear implementation. This is
  // a query only; it never credits Draws or enlarges source coverage.
  bool CoversMapped(Rect r,uint32_t source_width,uint32_t source_height,
                    uint32_t host_width,uint32_t host_height) const noexcept {
    if(!source_width || !source_height || source_width!=width_ ||
       source_height!=height_ || host_width>16384u || host_height>16384u ||
       !ValidQuery(r,host_width,host_height))return false;
    if(complete_)return true;
    std::array<Rect,kMaxRectangles> mapped{};
    size_t count=0;
    for(const auto& source:rectangles_) {
      Rect physical{};
      for(size_t axis=0;axis<4;++axis)
        physical[axis]=xdk::MapOriginalTexelEdge(source[axis],
            axis%2?source_height:source_width,axis%2?host_height:host_width);
      if(physical[0]<physical[2] && physical[1]<physical[3])
        mapped[count++]=physical;
    }
    return CoversRectangles(r,std::span<const Rect>(mapped.data(),count));
  }
 private:
  static constexpr size_t kMaxRectangles=64u;
  static bool ValidQuery(Rect r,uint32_t width,uint32_t height) noexcept {
    return width && height && r[0]>=0 && r[1]>=0 && r[2]>=r[0] && r[3]>=r[1] &&
        uint32_t(r[2])<=width && uint32_t(r[3])<=height;
  }
  // At most two Y edges and one interval per retained rectangle. All
  // scratch storage is bounded by the ledger's existing hard limit.
  // No per-query heap allocation in the native target planner/executor.
  static bool CoversRectangles(Rect r,std::span<const Rect> rectangles) noexcept {
    if(r[0]==r[2] || r[1]==r[3])return true;
    if(rectangles.empty() || rectangles.size()>kMaxRectangles)return false;
    // A single retained rectangle can prove an entire partial clear or
    // resolve query directly. No edge sorting or interval sweep is needed.
    const auto contains=[&r](const Rect& a) noexcept {
      return a[0]<=r[0] && a[1]<=r[1] && a[2]>=r[2] && a[3]>=r[3];
    };
    if(rectangles.size()==1)return contains(rectangles.front());
    std::array<int32_t,2+2*kMaxRectangles> edges{};
    size_t edge_count=2;
    edges[0]=r[1];edges[1]=r[3];
    for(const auto& a:rectangles){
      if(contains(a))return true;
      if(a[1]>r[1] && a[1]<r[3])edges[edge_count++]=a[1];
      if(a[3]>r[1] && a[3]<r[3])edges[edge_count++]=a[3];
    }
    std::sort(edges.begin(),edges.begin()+edge_count);
    const auto unique_end=std::unique(edges.begin(),edges.begin()+edge_count);
    std::array<std::array<int32_t,2>,kMaxRectangles> intervals{};
    for(auto y=edges.begin()+1;y!=unique_end;++y) {
      size_t count=0;
      for(const auto& a:rectangles)
        if(a[1]<=*(y-1) && a[3]>=*y)intervals[count++]={a[0],a[2]};
      std::sort(intervals.begin(),intervals.begin()+count);
      int32_t end=r[0];
      for(size_t i=0;i<count;++i) {
        const auto& a=intervals[i];
        if(a[0]>end)break;
        end=std::max(end,a[1]);
        if(end>=r[2])break;
      }
      if(end<r[2])return false;
    }
    return true;
  }
  uint32_t width_=0,height_=0;
  bool complete_=false;
  std::vector<Rect> rectangles_;
};
// Track the exact destination texel union of original partial copies.
// Both the planner and the physical GPU executor use this source lattice.
inline bool RecordOriginalResolveCoverage(OriginalClearCoverage& coverage,
    const xdk::OriginalResolveRegion& region,uint32_t sw,uint32_t sh,
    uint32_t dw,uint32_t dh) {
  if(!xdk::ValidOriginalResolveRegion(region,sw,sh,dw,dh) ||
     sw>8192u || sh>8192u || dw>8192u || dh>8192u)return false;
  const auto& s=region.source;const auto& d=region.destination;
  return coverage.Add({d[0],d[1],
      int32_t(int64_t(d[0])+s[2]-s[0]),
      int32_t(int64_t(d[1])+s[3]-s[1])},dw,dh);
}
inline bool RecordOriginalResolveCoverage(OriginalClearCoverage& coverage,
    const xdk::OriginalResolveRegion& region,uint32_t width,uint32_t height) {
  return RecordOriginalResolveCoverage(coverage,region,width,height,width,height);
}
} // namespace hulk::eor::gpu
