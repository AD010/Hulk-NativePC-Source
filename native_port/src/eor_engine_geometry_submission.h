#pragma once
#include <cstdint>
#include <optional>

namespace hulk::eor::native {
// Original USA EoR engine entrypoints 82667648, 826676C0 and 8268BF98. Source
// object identifiers are resource lookup keys, never host GPU handles.
// This boundary takes engine objects, not a GPU register/packet snapshot.
enum class EngineGeometryKind : uint8_t { IndexedTriangles, ScreenStrip, Points };
struct EngineGeometrySubmission {
  EngineGeometryKind kind;
  uint32_t geometry, engine, device, vertex, index, declaration, count;
};
// ReadWord(address) returns an optional decoded original 32-bit field.
// Reject corrupt/empty geometry; original signed divide-by-three truncation
// is accepted only for a complete triangle list, as in the existing route.
template<class ReadWord> inline std::optional<EngineGeometrySubmission>
PrepareEngineGeometrySubmission(EngineGeometryKind kind, uint32_t geometry,
    uint32_t engine, ReadWord read) noexcept {
  if(!geometry || !engine)return {};
  const bool quad=kind==EngineGeometryKind::ScreenStrip;
  const bool points=kind==EngineGeometryKind::Points;
  if(!quad && !points && kind!=EngineGeometryKind::IndexedTriangles)return {};
  const uint32_t decl_offset=quad?0xc30u:0x84u;
  const uint32_t vertex_offset=quad?0xc58u:0x60u;
  if(uint64_t(geometry)+decl_offset+4u>(uint64_t{1}<<32) ||
     uint64_t(geometry)+vertex_offset>UINT32_MAX ||
     uint64_t(engine)+4u>(uint64_t{1}<<32))return {};
  const auto device=read(engine),decl=read(geometry+decl_offset);
  if(!device || !*device || !decl || !*decl)return {};
  EngineGeometrySubmission out{kind,geometry,engine,*device,
      geometry+vertex_offset,0,*decl,4u};
  if(points) {
    // 8266770C reads geometry+12; table entry 1 is (1,0).
    const auto count=read(geometry+12u);
    if(!count || !*count)return {};
    out.count=*count;
  } else if(!quad) {
    // 8266768C divides signed geometry+16 by three. 82676288
    // multiplies the result by the original triangle-list factor 3.
    const auto count=read(geometry+16u);
    if(!count || !*count || *count>INT32_MAX || *count%3u)return {};
    out.index=geometry+0x30u;
    out.count=*count;
  }
  return out;
}
} // namespace hulk::eor::native
