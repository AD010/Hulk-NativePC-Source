#pragma once

#include "eor_archive.h"
#include "eor_dataset_document.h"
#include "eor_havok_dataset_entry.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace hulk::eor::dataset {

struct BruceBreakableVec3 final {
  float x = 0.0f;
  float y = 0.0f;
  float z = 0.0f;
};

struct BruceBreakableParticle final {
  std::uint32_t break_particle = 0;
  std::uint32_t break_particle_limpet = 0;
  std::uint32_t is_mortal = 0;
  std::uint32_t submodel = 0;
};

struct BruceBreakableAlignedParticle final {
  std::uint32_t break_particle = 0;
  std::uint32_t break_particle_limpet = 0;
  std::uint32_t is_mortal = 0;
  BruceBreakableVec3 position_offset{};
  BruceBreakableVec3 direction{};
};

struct BruceBreakablePickup final {
  std::uint32_t submodel = 0;
  std::int32_t carryable_type = 0;
  std::uint32_t break_sound = 0;
  std::uint32_t break_particle = 0;
  std::uint32_t is_weaponizable = 0;
};

struct BruceBreakableBreakForce final {
  std::uint32_t submodel = 0;
  BruceBreakableVec3 force{};
  std::uint32_t is_world_relative = 0;
};

struct BruceBreakableStage final {
  std::size_t source_offset = 0;
  std::int32_t carryable_type = 0;
  std::uint32_t is_throwable = 0;
  std::uint32_t is_attackable = 0;
  std::uint32_t is_weaponizable = 0;
  float health = 0.0f;
  std::uint32_t invincible = 0;
  std::uint32_t is_a_pushover = 0;
  float chain_damage = 0.0f;
  float chain_radius = 0.0f;
  std::int32_t chain_damage_type = 0;
  std::uint32_t model = 0;
  std::uint32_t havok = 0;
  std::uint32_t instance = 0;
  std::uint32_t main_submodel = 0;
  std::uint32_t disabled_submodel = 0;
  std::uint32_t hit_sound = 0;
  std::uint32_t hit_particle = 0;
  std::uint32_t break_sound = 0;
  std::vector<BruceBreakableParticle> break_particles;
  std::vector<BruceBreakableAlignedParticle> break_aligned_particles;
  std::vector<BruceBreakablePickup> fragment_carryables;
  std::vector<BruceBreakableBreakForce> extra_break_forces;
};

struct BruceBreakableHavokResourceReference final {
  hulk::eor::havok::DatasetPackfileKind kind =
      hulk::eor::havok::DatasetPackfileKind::Havok;
  std::uint32_t resource_hash = 0;
  friend bool operator==(const BruceBreakableHavokResourceReference&) = default;
};

struct BruceBreakableQuickData final {
  std::uint32_t resource_id = 0;
  std::size_t source_bytes = 0;
  std::int32_t object_type_a = 0;
  std::int32_t object_type_b = 0;
  std::int32_t object_type_c = 0;
  std::int32_t number_of_objects = 0;
  float lod_distance_squared = 0.0f;
  std::uint32_t fixed_when_not_in_motion = 0;
  std::uint32_t can_break_to_pickup = 0;
  std::int32_t target_priority = 0;
  std::int32_t weakness = 0;
  std::int32_t faction = 0;
  std::uint32_t unbroken_skeleton = 0;
  std::uint32_t havok_mopp_override = 0;
  std::vector<std::uint32_t> animation_ids;
  std::vector<BruceBreakableStage> stages;
};

// This decoder is intentionally restricted to the six USA BruceBreakable
// QuickData classes whose QDMetadatas records have been source-audited.
// The index must be the authenticated original USA INDEX.IND group map.
// A non-BruceBreakable QuickData returns nullopt; malformed matching data throws.
// The outer QuickDatas ID and exact byte extent must match the authenticated index.
[[nodiscard]] std::optional<BruceBreakableQuickData>
DecodeBruceBreakableQuickData(
    std::span<const std::byte> raw,
    const std::map<std::string, std::vector<::hulk::eor::Resource>>& index_groups,
    std::uint32_t resource_id);

// Decode all BruceBreakableData bodies in one parsed Dataset's QuickDatas group.
// Other QuickData classes are intentionally ignored.
[[nodiscard]] std::vector<BruceBreakableQuickData>
DecodeBruceBreakableQuickDataGroup(
    const OwnedDatasetDocument& document,
    const std::map<std::string, std::vector<::hulk::eor::Resource>>& index_groups);

// Extract unique nonzero stage.model references from the six audited
// BruceBreakable QuickData classes. Call only with decoder-produced records;
// source order is preserved and these IDs are asset references, not placements.
[[nodiscard]] std::vector<std::uint32_t>
CollectBruceBreakableModelResourceHashes(
    std::span<const BruceBreakableQuickData> records);

// Collect typed, nonzero nested Havok/HavokMopp IDs from source-decoded
// BruceBreakable records. The USA INDEX groups are different namespaces:
// identical numeric hashes in Havoks and HavokMopps remain distinct.
// Root overrides are emitted before stage Havok references; duplicate
// (kind,hash) pairs preserve first-seen source order.
[[nodiscard]] std::vector<BruceBreakableHavokResourceReference>
CollectBruceBreakableHavokResourceReferences(
    std::span<const BruceBreakableQuickData> records);

}  // namespace hulk::eor::dataset
