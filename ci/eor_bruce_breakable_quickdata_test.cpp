#include "eor_bruce_breakable_quickdata.h"

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace hulk::eor;
using namespace hulk::eor::dataset;

namespace {
void Be32(std::vector<std::byte>& out, std::uint32_t value) {
  out.push_back(static_cast<std::byte>(value >> 24u));
  out.push_back(static_cast<std::byte>(value >> 16u));
  out.push_back(static_cast<std::byte>(value >> 8u));
  out.push_back(static_cast<std::byte>(value));
}

std::uint32_t ReadBe32(std::span<const std::byte> bytes, std::size_t at) {
  assert(at + 4u <= bytes.size());
  return (std::uint32_t(std::to_integer<std::uint8_t>(bytes[at])) << 24u) |
      (std::uint32_t(std::to_integer<std::uint8_t>(bytes[at + 1u])) << 16u) |
      (std::uint32_t(std::to_integer<std::uint8_t>(bytes[at + 2u])) << 8u) |
      std::uint32_t(std::to_integer<std::uint8_t>(bytes[at + 3u]));
}

void PutBe32(std::vector<std::byte>& out, std::size_t at, std::uint32_t value) {
  assert(at + 4u <= out.size());
  out[at] = static_cast<std::byte>(value >> 24u);
  out[at + 1u] = static_cast<std::byte>(value >> 16u);
  out[at + 2u] = static_cast<std::byte>(value >> 8u);
  out[at + 3u] = static_cast<std::byte>(value);
}

void PutFloat(std::vector<std::byte>& out, std::size_t at, float value) {
  PutBe32(out, at, std::bit_cast<std::uint32_t>(value));
}

void AddString(std::vector<std::byte>& out, std::string_view text) {
  for (const char c : text)
    out.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
  out.push_back(std::byte{0});
}

std::vector<std::byte> MakeQuickData(std::string_view root_class =
    "&bruceclasslib_BruceBreakableData",
    bool append_unreferenced_string = false) {
  constexpr std::uint32_t object_array_offset = 64u;
  constexpr std::uint32_t relocation_offset = 156u;
  constexpr std::uint32_t relocation_bytes = 16u;
  constexpr std::uint32_t data_string_offset = relocation_offset + relocation_bytes;
  const std::string stage_class = "&bruceclasslib_BruceBreakableStage";
  std::vector<std::byte> data(relocation_offset, std::byte{0});

  PutBe32(data, 4u, 2u);
  PutBe32(data, 8u, std::bit_cast<std::uint32_t>(std::int32_t{-1}));
  PutBe32(data, 16u, 5u);
  PutFloat(data, 20u, 123.5f);
  PutBe32(data, 24u, 1u);
  PutBe32(data, 32u, 7u);
  PutBe32(data, 36u, 2u);
  PutBe32(data, 40u, std::bit_cast<std::uint32_t>(std::int32_t{-3}));
  PutBe32(data, 44u, 0x01020304u);
  PutBe32(data, 48u, 0x05060708u);
  PutBe32(data, 56u, object_array_offset);
  PutBe32(data, 60u, 1u);

  PutBe32(data, object_array_offset + 4u,
          std::bit_cast<std::uint32_t>(std::int32_t{-2}));
  PutBe32(data, object_array_offset + 8u, 1u);
  PutBe32(data, object_array_offset + 12u, 1u);
  PutBe32(data, object_array_offset + 16u, 1u);
  PutFloat(data, object_array_offset + 20u, 100.0f);
  PutBe32(data, object_array_offset + 24u, 0u);
  PutBe32(data, object_array_offset + 28u, 1u);
  PutFloat(data, object_array_offset + 32u, 15.0f);
  PutFloat(data, object_array_offset + 36u, 2.5f);
  PutBe32(data, object_array_offset + 40u, 3u);
  PutBe32(data, object_array_offset + 44u, 0x11000001u);
  PutBe32(data, object_array_offset + 48u, 0x11000002u);
  PutBe32(data, object_array_offset + 52u, 99u);
  PutBe32(data, object_array_offset + 56u, 4u);
  PutBe32(data, object_array_offset + 60u, 5u);
  PutBe32(data, object_array_offset + 64u, 0x11000003u);
  PutBe32(data, object_array_offset + 68u, 0x11000004u);
  PutBe32(data, object_array_offset + 72u, 0x11000005u);

  // Class fixups reference the shared root/stage strings at the end of the payload.
  Be32(data, 0u);
  Be32(data, data_string_offset);
  Be32(data, object_array_offset);
  Be32(data, data_string_offset + static_cast<std::uint32_t>(root_class.size() + 1u));
  AddString(data, root_class);
  AddString(data, stage_class);
  if (append_unreferenced_string)
    AddString(data, "missionmarkerstyles\\x95vStyles\\x95[2091273357]");

  const auto footer_offset = static_cast<std::uint32_t>(
      (72u + data.size() + 3u) & ~std::size_t{3u});
  std::vector<std::byte> out(72u, std::byte{0});
  PutBe32(out, 0u, 72u);
  PutBe32(out, 4u, 72u);
  PutBe32(out, 8u, static_cast<std::uint32_t>(data.size()));
  PutBe32(out, 12u, footer_offset);
  PutBe32(out, 16u, 12u);
  PutBe32(out, 24u, relocation_offset);
  PutBe32(out, 28u, relocation_bytes);
  out.insert(out.end(), data.begin(), data.end());
  while (out.size() < footer_offset) out.push_back(std::byte{0});
  // 17 encodes the four relocation-table lanes; 56 is Data::stages.
  Be32(out, relocation_bytes + 1u);
  Be32(out, relocation_offset);
  Be32(out, 56u);
  assert(out.size() == std::size_t(footer_offset) + 12u);
  return out;
}

std::map<std::string, std::vector<Resource>> FixtureIndex(
    std::uint32_t resource_id, std::uint32_t resource_size) {
  std::map<std::string, std::vector<Resource>> groups;
  groups["QuickDatas"].push_back({resource_id, 0u, resource_size, 0u});
  groups["Skeletons"].push_back({0x01020304u, 0u, 0u, 0u});
  groups["HavokMopps"].push_back({0x05060708u, 0u, 0u, 0u});
  groups["Models"].push_back({0x11000001u, 0u, 0u, 0u});
  groups["Havoks"].push_back({0x11000002u, 0u, 0u, 0u});
  groups["Sounds"].push_back({0x11000003u, 0u, 0u, 0u});
  groups["PclEffects"].push_back({0x11000004u, 0u, 0u, 0u});
  groups["Sounds"].push_back({0x11000005u, 0u, 0u, 0u});
  std::sort(groups["Sounds"].begin(), groups["Sounds"].end(),
      [](const Resource& a, const Resource& b) { return a.hash < b.hash; });
  return groups;
}

void MustThrow(const std::function<void()>& action) {
  bool threw = false;
  try { action(); } catch (const std::exception&) { threw = true; }
  assert(threw);
}
}  // namespace

int main() {
  constexpr std::uint32_t kResourceId = 0x12345678u;
  const auto raw = MakeQuickData();
  const auto groups = FixtureIndex(kResourceId, static_cast<std::uint32_t>(raw.size()));
  const auto decoded = DecodeBruceBreakableQuickData(raw, groups, kResourceId);
  assert(decoded);
  assert(decoded->resource_id == kResourceId);
  assert(decoded->source_bytes == raw.size());
  assert(decoded->object_type_a == 2);
  assert(decoded->object_type_b == -1);
  assert(decoded->number_of_objects == 5);
  assert(decoded->lod_distance_squared == 123.5f);
  assert(decoded->fixed_when_not_in_motion == 1u);
  assert(decoded->target_priority == 7);
  assert(decoded->weakness == 2);
  assert(decoded->faction == -3);
  assert(decoded->unbroken_skeleton == 0x01020304u);
  assert(decoded->havok_mopp_override == 0x05060708u);
  assert(decoded->stages.size() == 1u);
  const auto& stage = decoded->stages.front();
  assert(stage.source_offset == 64u);
  assert(stage.carryable_type == -2);
  assert(stage.is_throwable == 1u && stage.is_attackable == 1u);
  assert(stage.is_weaponizable == 1u && stage.health == 100.0f);
  assert(stage.is_a_pushover == 1u);
  assert(stage.chain_damage == 15.0f && stage.chain_radius == 2.5f);
  assert(stage.chain_damage_type == 3);
  assert(stage.model == 0x11000001u && stage.havok == 0x11000002u);
  assert(stage.instance == 99u && stage.main_submodel == 4u);
  assert(stage.disabled_submodel == 5u);
  assert(stage.hit_sound == 0x11000003u);
  assert(stage.hit_particle == 0x11000004u);
  assert(stage.break_sound == 0x11000005u);
  assert(stage.break_particles.empty() && stage.break_aligned_particles.empty());
  assert(stage.fragment_carryables.empty() && stage.extra_break_forces.empty());

  OwnedDatasetDocument document;
  document.resource.group_stream = raw;
  Group quickdata_group;
  quickdata_group.name = "QuickDatas";
  quickdata_group.records.push_back({kResourceId,
      static_cast<std::uint32_t>(raw.size()), 0u, 0u});
  document.groups.push_back(std::move(quickdata_group));
  const auto group_decoded = DecodeBruceBreakableQuickDataGroup(document, groups);
  assert(group_decoded.size() == 1u);
  assert(group_decoded.front().resource_id == kResourceId);
  auto no_quickdata_group = document;
  no_quickdata_group.groups.clear();
  assert(DecodeBruceBreakableQuickDataGroup(no_quickdata_group, groups).empty());

  auto malformed_body_document = document;
  malformed_body_document.groups.front().records.front().body_offset =
      malformed_body_document.resource.group_stream.size();
  MustThrow([&] {
    (void)DecodeBruceBreakableQuickDataGroup(malformed_body_document, groups);
  });

  auto bad_header = raw;
  bad_header[3] = std::byte{0};
  MustThrow([&] { (void)DecodeBruceBreakableQuickData(bad_header, groups, kResourceId); });

  auto bad_relocation = raw;
  const auto footer = ReadBe32(bad_relocation, 12u);
  PutBe32(bad_relocation, footer + 8u, 60u);
  MustThrow([&] { (void)DecodeBruceBreakableQuickData(bad_relocation, groups, kResourceId); });

  auto bad_model = groups;
  bad_model.erase("Models");
  MustThrow([&] { (void)DecodeBruceBreakableQuickData(raw, bad_model, kResourceId); });

  MustThrow([&] { (void)DecodeBruceBreakableQuickData(raw, groups, 0u); });
  MustThrow([&] { (void)DecodeBruceBreakableQuickData(raw, groups, kResourceId + 1u); });
  auto bad_outer_extent = groups;
  bad_outer_extent["QuickDatas"][0].size += 1u;
  MustThrow([&] { (void)DecodeBruceBreakableQuickData(raw, bad_outer_extent, kResourceId); });

  auto non_target = MakeQuickData("&bruceclasslib_UnrelatedData");
  auto non_target_index = FixtureIndex(2u, static_cast<std::uint32_t>(non_target.size()));
  assert(!DecodeBruceBreakableQuickData(non_target, non_target_index, 2u));

  // Retail non-Bruce QuickDatas may carry valid string references that are
  // not class fixups. They must remain opaque instead of failing the strict
  // BruceBreakable string-arena ownership check.
  auto non_target_with_extra_string =
      MakeQuickData("&bruceclasslib_Mission", true);
  auto non_target_extra_index = FixtureIndex(
      3u, static_cast<std::uint32_t>(non_target_with_extra_string.size()));
  assert(!DecodeBruceBreakableQuickData(
      non_target_with_extra_string, non_target_extra_index, 3u));

  // The same extra string is not admitted for the supported root: matching
  // BruceBreakable graphs still require exact class-string ownership.
  auto target_with_extra_string =
      MakeQuickData("&bruceclasslib_BruceBreakableData", true);
  auto target_extra_index = FixtureIndex(
      4u, static_cast<std::uint32_t>(target_with_extra_string.size()));
  MustThrow([&] {
    (void)DecodeBruceBreakableQuickData(
        target_with_extra_string, target_extra_index, 4u);
  });

  std::vector<BruceBreakableQuickData> decoded_records(2u);
  decoded_records[0].resource_id=0xA001u;
  decoded_records[0].stages.resize(3u);
  decoded_records[0].stages[0].model=0x11000001u;
  decoded_records[0].stages[1].model=0u;
  decoded_records[0].stages[2].model=0x11000002u;
  decoded_records[1].resource_id=0xA002u;
  decoded_records[1].stages.resize(2u);
  decoded_records[1].stages[0].model=0x11000001u;
  decoded_records[1].stages[1].model=0x11000003u;
  const auto model_refs=CollectBruceBreakableModelResourceHashes(decoded_records);
  assert((model_refs==std::vector<std::uint32_t>{
      0x11000001u,0x11000002u,0x11000003u}));
  decoded_records[1].resource_id=0u;
  MustThrow([&]{(void)CollectBruceBreakableModelResourceHashes(decoded_records);});
  decoded_records[1].resource_id=0xA002u;

  // Havoks and HavokMopps are separate authenticated index namespaces.
  // Deduplication is by (kind,hash), not by the raw 32-bit hash alone.
  decoded_records[0].havok_mopp_override=0x22000001u;
  decoded_records[0].stages[0].havok=0x33000001u;
  decoded_records[0].stages[1].havok=0u;
  decoded_records[0].stages[2].havok=0x22000001u;
  decoded_records[1].havok_mopp_override=0x22000001u;
  decoded_records[1].stages[0].havok=0x33000002u;
  decoded_records[1].stages[1].havok=0x22000001u;
  using HavokKind=hulk::eor::havok::DatasetPackfileKind;
  const auto havok_refs=CollectBruceBreakableHavokResourceReferences(decoded_records);
  assert((havok_refs==std::vector<BruceBreakableHavokResourceReference>{
      {HavokKind::HavokMopp,0x22000001u},
      {HavokKind::Havok,0x33000001u},
      {HavokKind::Havok,0x22000001u},
      {HavokKind::Havok,0x33000002u}}));
  decoded_records[1].resource_id=0u;
  MustThrow([&]{(void)CollectBruceBreakableHavokResourceReferences(decoded_records);});
  std::cout << "source-bounded BruceBreakable QuickData object graph, resource links, relocation coverage, and malformed-input rejection passed\n";
  return 0;
}
