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
  uint32_t vertex_stride=0;
};
// Method entry retains only identity: declaration lazy realization can replace
// the actual object before Draw (826761D8 calls 826623B8).
struct EngineGeometryEntry {
  EngineGeometryKind kind;
  uint32_t geometry, engine;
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
// The original engine setters publish the declaration wrapper at engine+12
// (8267620C), stream-0 wrapper at +16 (82676278), index wrapper at +20
// (826761B8), and byte stride at +24 (82676214). Read after those setters.
template<class ReadWord> inline std::optional<EngineGeometrySubmission>
ReadBoundEngineGeometry(const EngineGeometryEntry& entry,ReadWord read) noexcept {
  auto out=PrepareEngineGeometrySubmission(entry.kind,entry.geometry,entry.engine,read);
  if(!out || uint64_t(entry.engine)+28u>(uint64_t{1}<<32))return {};
  const bool quad=entry.kind==EngineGeometryKind::ScreenStrip;
  const auto declaration=entry.geometry+(quad?0xc30u:0x84u);
  if(uint64_t(declaration)+8u>(uint64_t{1}<<32))return {};
  const auto vertex=entry.geometry+(quad?0xc50u:0x58u);
  const auto bound_decl=read(entry.engine+12u),bound_vertex=read(entry.engine+16u);
  const auto stride=read(entry.engine+24u),decl_stride=read(declaration+4u);
  if(!bound_decl || *bound_decl!=declaration || !bound_vertex || *bound_vertex!=vertex ||
     !stride || !decl_stride || *stride!=*decl_stride || !*stride ||
     *stride>1020u || *stride%4u)return {};
  if(!quad) {
    const auto bound_index=read(entry.engine+20u);
    if(!bound_index || *bound_index!=entry.geometry+0x24u)return {};
  }
  out->vertex_stride=*stride;
  return out;
}
struct EngineVertexAllocation {
  uint32_t object, address, bytes, stride;
};
// 82676230 binds stream 0 with byte offset zero and engine+24 stride.
// Decode only the original resource's allocation metadata, not device
// fetch registers. This is a source-data adapter, not Xenos execution.
template<class ReadWord> inline std::optional<EngineVertexAllocation>
ReadEngineVertexAllocation(uint32_t object,uint32_t stride,ReadWord read) noexcept {
  if(!object || !stride || stride>1020u || stride%4u ||
     uint64_t(object)+32u>(uint64_t{1}<<32))return {};
  const auto tagged=read(object+24u),size=read(object+28u);
  if(!tagged || !size || (*tagged&3u)!=3u)return {};
  const auto address=*tagged&~3u,bytes=*size&0x03fffffcu;
  if(!address || !bytes || uint64_t(address)+bytes>(uint64_t{1}<<32))return {};
  return EngineVertexAllocation{object,address,bytes,stride};
}
} // namespace hulk::eor::native
