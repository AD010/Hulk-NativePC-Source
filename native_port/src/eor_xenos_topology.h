#pragma once
#include <cstdint>
#include <optional>

namespace hulk::eor::xdk {
// Raw Xbox XDK / Xenos draw initiator values, NOT desktop D3DPRIMITIVETYPE.
// The original USA DrawVertices 0x8288df30 forwards r4 to the packet.
inline constexpr uint32_t kOriginalPointList=1u;
inline constexpr uint32_t kOriginalLineList=2u;
inline constexpr uint32_t kOriginalLineStrip=3u;
inline constexpr uint32_t kOriginalTriangleList=4u;
inline constexpr uint32_t kOriginalTriangleFan=5u;
inline constexpr uint32_t kOriginalTriangleStrip=6u;
inline constexpr uint32_t kOriginalRectList=8u;
inline constexpr uint32_t kOriginalQuadList=13u;
// Exact arithmetic of Debug shader helper 0x82651858, at
// 0x826518c4..0x826518f8. The original property 102 is optional;
// absent is equivalent to zero. This maps the source enum, NOT a
// desktop D3D enum. It does not authorize line or RECTLIST replay.
inline constexpr uint32_t OriginalDebugPrimitive(uint32_t property102) noexcept {
  switch(property102) {
    case 1u:return kOriginalTriangleStrip;
    case 2u:return kOriginalLineList;
    case 3u:return kOriginalLineStrip;
    default:return kOriginalTriangleList;
  }
}

// The original 0x820252d8 table encodes line-list (2,0) and
// line-strip (1,1). EndVertices already receives an element count.
// Expand a strip into ordered pairs, without modifying vertex data.
inline constexpr std::optional<uint32_t> OriginalLineListIndexCount(
    uint32_t primitive,uint32_t elements) noexcept {
  if(elements<2u)return {};
  if(primitive==kOriginalLineList)
    return !(elements&1u)?std::optional<uint32_t>{elements}:std::nullopt;
  if(primitive==kOriginalLineStrip && elements-1u<=UINT32_MAX/2u)
    return (elements-1u)*2u;
  return {};
}
inline constexpr uint32_t OriginalLineListSourcePosition(
    uint32_t primitive,uint32_t index) noexcept {
  if(primitive==kOriginalLineList)return index;
  if(primitive==kOriginalLineStrip)return index/2u+index%2u;
  return UINT32_MAX;
}
// USA XDK initializer 828a09d8/828a09f0 stores the default line
// control 8 at device+10604 (PA_SU_LINE_CNTL, register 0x2282).
// Only ordinary solid lines using that default are eligible. This is
// not an implementation of custom width, stippling or raster AA.
inline constexpr bool OriginalDefaultLineRaster(uint32_t control,
    uint32_t stipple) noexcept {return control==8u && stipple==0u;}

inline constexpr uint32_t OriginalTriangleFanVertex(
    uint32_t triangle,uint32_t corner) noexcept {
  return corner==0u ? 0u : triangle+corner;
}
inline constexpr uint32_t OriginalTriangleStripVertex(
    uint32_t triangle,uint32_t corner) noexcept {
  // Keep consistent face orientation when expanding alternating strip triangles.
  return triangle+(corner<2u ? corner^(triangle&1u) : corner);
}
// Checked native equivalent of the original EoR wrapper at 0x826762c0
// and 0x82676400: element_count = table[primitive].scale * count + bias.
// The original BE table at 0x820252d8 contains (3,0), (1,2), (1,2)
// and (4,0) for these four topologies. Only already-supported triangle
// and quad modes are admitted; RECTLIST needs a separate vertex producer.
inline constexpr std::optional<uint32_t> OriginalPrimitiveElementCount(
    uint32_t primitive,uint32_t count) noexcept {
  if(!count)return {};
  uint64_t elements=0;
  switch(primitive) {
    case kOriginalTriangleList: elements=uint64_t(count)*3u;break;
    case kOriginalTriangleFan:
    case kOriginalTriangleStrip:elements=uint64_t(count)+2u;break;
    case kOriginalQuadList:elements=uint64_t(count)*4u;break;
    default:return {};
  }
  if(elements>UINT32_MAX)return {};
  return static_cast<uint32_t>(elements);
}
// XDK DrawVertices receives the already-converted element count, NOT
// the engine's primitive count. Preserve this distinction for indexed
// and immediate draws as well. The native backend consumes triangle lists.
inline constexpr std::optional<uint32_t> OriginalTriangleListIndexCount(
    uint32_t primitive,uint32_t elements) noexcept {
  uint32_t count=0;
  switch(primitive) {
    case kOriginalTriangleList:count=elements/3u;break;
    case kOriginalTriangleFan:
    case kOriginalTriangleStrip:if(elements<3u)return {};count=elements-2u;break;
    case kOriginalQuadList:count=elements/4u;break;
    default:return {};
  }
  const auto original=OriginalPrimitiveElementCount(primitive,count);
  if(!original || *original!=elements)return {};
  const uint64_t indices=uint64_t(count)*(primitive==kOriginalQuadList?6u:3u);
  if(indices>UINT32_MAX)return {};
  return static_cast<uint32_t>(indices);
}
// Precondition: index < OriginalTriangleListIndexCount(primitive,elements).
// Returns the position in the original element sequence, not a VB offset.
// All callers validate the topology and count before traversing the list.
inline constexpr uint32_t OriginalTriangleListSourcePosition(
    uint32_t primitive,uint32_t index) noexcept {
  switch(primitive) {
    case kOriginalTriangleList:return index;
    case kOriginalTriangleFan:return OriginalTriangleFanVertex(index/3u,index%3u);
    case kOriginalTriangleStrip:return OriginalTriangleStripVertex(index/3u,index%3u);
    case kOriginalQuadList:{
      constexpr uint32_t corners[]{0u,1u,2u,0u,2u,3u};
      return (index/6u)*4u+corners[index%6u];
    }
    default:return UINT32_MAX;
  }
}
} // namespace hulk::eor::xdk
