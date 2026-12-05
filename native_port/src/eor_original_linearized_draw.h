#pragma once
#include "eor_xenos_topology.h"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace hulk::eor::gpu::live {
struct LinearizedOriginalDraw {
  uint32_t first=0,count=0;
  int32_t base=0;
  bool operator==(const LinearizedOriginalDraw&) const=default;
};
// An additive signed base does not change adjacent index differences.
// Match those exact differences, then independently validate the base.
// This preserves the first valid window, including overlapping matches.
inline std::optional<LinearizedOriginalDraw> FindOriginalLinearizedIndexWindow(
    std::span<const uint32_t> indices,uint32_t primitive,uint32_t vertex_count,
    uint32_t first_vertex) {
  if(primitive!=xdk::kOriginalTriangleList && primitive!=xdk::kOriginalTriangleStrip)return {};
  const auto count=xdk::OriginalTriangleListIndexCount(primitive,vertex_count);
  if(!count || *count>indices.size() || indices.size()>UINT32_MAX ||
     uint64_t(first_vertex)+vertex_count>uint64_t(UINT32_MAX)+1u)return {};
  const auto position=[&](uint32_t i) {return xdk::OriginalTriangleListSourcePosition(primitive,i);};
  const auto candidate=[&](size_t i)->std::optional<LinearizedOriginalDraw> {
    const int64_t base=int64_t(first_vertex)-indices[i];
    if(base<INT32_MIN || base>INT32_MAX)return {};
    return LinearizedOriginalDraw{static_cast<uint32_t>(i),*count,static_cast<int32_t>(base)};
  };
  // Small draws (such as frontend quads) avoid allocating a prefix table.
  if(*count<=12u) {
    for(size_t i=0;i<=indices.size()-*count;++i) {
      const auto match=candidate(i);
      if(!match)continue;
      uint32_t j=1;
      for(;j<*count;++j)
        if(int64_t(indices[i+j])+match->base!=int64_t(first_vertex)+position(j))break;
      if(j==*count)return match;
    }
    return {};
  }
  const uint32_t n=*count-1u;
  const auto delta=[&](uint32_t i) {return int64_t(position(i+1u))-position(i);};
  std::vector<uint32_t> prefix(n);
  for(uint32_t i=1,k=0;i<n;++i) {
    const auto d=delta(i);
    while(k && d!=delta(k))k=prefix[k-1u];
    if(d==delta(k))++k;
    prefix[i]=k;
  }
  uint32_t k=0;
  for(size_t i=1;i<indices.size();++i) {
    const int64_t d=int64_t(indices[i])-indices[i-1u];
    while(k && d!=delta(k))k=prefix[k-1u];
    if(d==delta(k))++k;
    if(k==n) {
      if(const auto match=candidate(i-n))return match;
      k=prefix[k-1u];
    }
  }
  return {};
}
} // namespace hulk::eor::gpu::live
