// Native original Havok packfile envelope from EoR Havoks / HavokMopps.
// Does NOT deserialize physics shape graphs or modify the game's solver.
#pragma once
#include "eor_havok_type_refs.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>
namespace hulk::eor::havok {
enum class Platform { PC, Xbox360 };
struct Section {
  uint32_t absolute_start = 0, local_fixups = 0, global_fixups = 0;
  uint32_t virtual_fixups = 0, exports = 0, imports = 0, end = 0;
};
struct Packfile {
  uint32_t indexed_hash = 0, file_version = 0, sections = 0;
  size_t header_offset = 0, payload_bytes = 0;
  Platform platform = Platform::PC;
  std::array<Section,3> section_table{};
};
Packfile Inspect(std::span<const std::byte> bytes,
                 uint32_t index_hash, Platform platform);
enum class FixupKind { Local, Global, VirtualClass };
struct Fixup {
  FixupKind kind = FixupKind::Local;
  uint32_t from_section = 0, from_offset = 0;
  uint32_t to_section = 0, to_offset = 0;
};
// Section-relative original Havok relocation edges, never host pointers.
std::vector<Fixup> DecodeFixups(std::span<const std::byte> bytes,
                                uint32_t index_hash, Platform platform);
// Typed original object identities; not native Havok object instances.
TypedGraph DecodeTypedGraph(std::span<const std::byte> bytes,
                            uint32_t index_hash, Platform platform);
// Original HavokMopps resource. The five source object offsets are
// serialized section-relative identities, never host ABI addresses.
// MOPP instructions are opaque bytecode: do not endian-swap them.
// Immutable result of the source hkpMoppBvTreeShape finish routine.
// Offsets are relative to __data__, never guest virtual addresses.
// copied_vector is the exact VMX128 lvx/stvx byte result.
struct OriginalMoppBvTreeFinishSnapshot {
  ObjectRef shape{};
  ObjectRef code{};
  uint32_t vector_source_section_offset = 0;
  uint32_t vector_destination_section_offset = 0;
  std::array<std::byte,16> copied_vector{};
  uint32_t initialized_field_20 = 0;
  uint32_t initialized_field_24 = 0;
  uint16_t reference_count = 1;
  uint8_t shape_tag = 11;
  uint32_t secondary_member_offset = 48;
};
// Source-specific snapshot of the supported hkpStorageExtendedMeshShape
// finish branch (one mesh subpart, zero shape subparts). All references are
// section-relative; no guest pointer is stored.
enum class OriginalMoppFinishValueKind : uint8_t {
  Scalar,
  SectionReference,
};
struct OriginalMoppFinishValue {
  OriginalMoppFinishValueKind kind = OriginalMoppFinishValueKind::Scalar;
  uint32_t scalar_value = 0;
  uint32_t section_offset = 0;
};
struct OriginalMoppStorageMeshFinishSnapshot {
  ObjectRef shape{};
  ObjectRef subpart_storage{};
  uint32_t source_subpart_section_offset = 0;
  uint32_t storage_section_offset = 0;
  uint32_t target_subpart_section_offset = 0;
  std::array<std::byte,64> normalized_subpart{};
  OriginalMoppFinishValue initialized_member_04{};
  OriginalMoppFinishValue initialized_member_0c{};
  OriginalMoppFinishValue initialized_member_14{};
  OriginalMoppFinishValue initialized_member_30{};
  uint8_t source_branch_byte_01 = 0;
  uint8_t source_branch_byte_38 = 0;
  uint8_t selected_storage_member_offset = 0x20;
  uint32_t mesh_subpart_count = 1;
  uint32_t shape_subpart_count = 0;
  uint16_t reference_count = 1;
  uint8_t shape_tag = 15;
  uint32_t secondary_member_offset = 0x10;
};
struct OriginalMoppResource {
  TypedGraph graph;
  std::array<ObjectRef,5> roots{};
  std::vector<std::byte> instructions;
  OriginalMoppBvTreeFinishSnapshot bv_tree_finish{};
  OriginalMoppStorageMeshFinishSnapshot storage_mesh_finish{};
};
OriginalMoppResource DecodeOriginalMopp(std::span<const std::byte> bytes,
                                        uint32_t index_hash, Platform platform);
} // namespace hulk::eor::havok
