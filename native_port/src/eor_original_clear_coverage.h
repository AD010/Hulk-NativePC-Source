#pragma once
#include "eor_original_resolve_region.h"
#include <algorithm>
#include <array>
#include <cstdint>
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
    // Limit worst-case planner work. Excess rectangles are not credited,
    // but a later original full clear still establishes initialization.
    if(rectangles_.size()>=64u)return false;
    rectangles_.push_back(r);
    if(!Covers(Rect{0,0,int32_t(width),int32_t(height)},width,height))return false;
    complete_=true;rectangles_.clear();return true;
  }
  // Prove coverage of the region actually consumed, not its bounding box
  // or the entire allocation. Dimensions must match the original owner.
  bool Covers(Rect r,uint32_t width,uint32_t height) const {
    if(!width || !height || width!=width_ || height!=height_ ||
       r[0]<0 || r[1]<0 || r[2]<r[0] || r[3]<r[1] ||
       uint32_t(r[2])>width || uint32_t(r[3])>height)return false;
    if(complete_ || r[0]==r[2] || r[1]==r[3])return true;
    std::vector<int32_t> edges{r[1],r[3]};
    for(const auto& a:rectangles_){
      if(a[1]>r[1] && a[1]<r[3])edges.push_back(a[1]);
      if(a[3]>r[1] && a[3]<r[3])edges.push_back(a[3]);
    }
    std::sort(edges.begin(),edges.end());
    edges.erase(std::unique(edges.begin(),edges.end()),edges.end());
    std::vector<std::array<int32_t,2>> intervals;
    intervals.reserve(rectangles_.size());
    for(size_t i=1;i<edges.size();++i) {
      intervals.clear();
      for(const auto& a:rectangles_)
        if(a[1]<=edges[i-1] && a[3]>=edges[i])intervals.push_back({a[0],a[2]});
      std::sort(intervals.begin(),intervals.end());
      int32_t end=r[0];
      for(const auto& a:intervals) {
        if(a[0]>end)break;
        end=std::max(end,a[1]);
        if(end>=r[2])break;
      }
      if(end<r[2])return false;
    }
    return true;
  }
 private:
  uint32_t width_=0,height_=0;
  bool complete_=false;
  std::vector<Rect> rectangles_;
};
// Track the exact destination texel union of original partial copies.
// Both the planner and the physical GPU executor use this source lattice.
inline bool RecordOriginalResolveCoverage(OriginalClearCoverage& coverage,
    const xdk::OriginalResolveRegion& region,uint32_t width,uint32_t height) {
  if(!xdk::ValidOriginalResolveRegion(region,width,height,width,height) ||
     width>8192u || height>8192u)return false;
  const auto& s=region.source;const auto& d=region.destination;
  return coverage.Add({d[0],d[1],
      int32_t(int64_t(d[0])+s[2]-s[0]),
      int32_t(int64_t(d[1])+s[3]-s[1])},width,height);
}
} // namespace hulk::eor::gpu
