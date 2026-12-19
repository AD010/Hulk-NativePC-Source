#pragma once
// Decode original Xbox 360 EoR indexed model geometry directly to host CPU buffers.
// No guest GPU packets, PM4, ReXGlue, Xenia, or original game binary redistribution.
#include "eor_model_resource.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>
namespace hulk::eor::model {
struct NativePosition { float x=0.f,y=0.f,z=0.f; };
// Runtime-only, host-normalized vertex input. It contains no Xbox declaration
// bytes or big-endian packed stream: the offline converter has already applied
// the source-proven encoding and preserved its IEEE payload.
struct NativeHostVertexAttribute {
 uint8_t components=4;
 bool integer=false;
 bool vertex_ordinal=false;
 std::vector<std::array<float,4>> float_values;
 std::vector<std::array<uint32_t,4>> integer_values;
};
struct NativeIndexedMesh {
 size_t source_header_offset=0,source_indices_offset=0,source_vertices_offset=0;
 uint32_t original_vertex_stride=0,original_attribute_count=0;
 uint32_t source_attribute_declaration_count=0; // offline source provenance only
 std::vector<std::array<std::byte,4>> original_attribute_declarations;
 std::vector<NativePosition> positions;
 std::vector<uint32_t> triangle_list_indices;
 // Legacy source bytes are populated only by the offline/Xbox archive decoder.
 std::vector<std::byte> original_vertex_stream;
 // true means this mesh arrived from the versioned, host-native PC package.
 bool native_pc_package_payload=false;
 std::vector<NativeHostVertexAttribute> host_attributes;
};
std::vector<NativeIndexedMesh> DecodeNativeXboxIndexedMeshes(
 std::span<const std::byte> original_model);
}
