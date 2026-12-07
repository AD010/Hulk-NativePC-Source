#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace hulk::eor::gpu {
// Stage-local scalar AOT UBO. Zero dimensions select the original
// physical GetDimensions path. Only a verified Resolve may set a slot.
using ResolveTexelExtents=std::array<std::array<float,4>,16>;
static_assert(sizeof(ResolveTexelExtents)==256);
inline bool SetResolveTexelExtent(ResolveTexelExtents& extents,uint32_t slot,
    uint32_t source_width,uint32_t source_height,uint32_t host_width,uint32_t host_height) noexcept {
  if(slot>=extents.size() || !source_width || !source_height ||
     source_width>8192u || source_height>8192u || !host_width || !host_height)return false;
  extents[slot]=source_width==host_width && source_height==host_height ?
      std::array<float,4>{} : std::array<float,4>{float(source_width),float(source_height),0.f,0.f};
  return true;
}
} // namespace hulk::eor::gpu
