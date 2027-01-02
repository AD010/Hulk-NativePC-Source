#include "eor_bruce_breakable_quickdata.h"
#include "eor_dataset_group_codec.h"

#include <algorithm>
#include <bit>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <unordered_set>
#include <vector>

namespace hulk::eor::dataset {
namespace {
constexpr std::size_t kHeaderBytes = 72u;
constexpr std::size_t kMaxQuickDataBytes = 32u << 20;
constexpr std::uint32_t kMaxArrayItems = 10000u;

struct Envelope final {
  std::span<const std::byte> raw;
  std::span<const std::byte> data;
  std::uint32_t data_bytes = 0;
  std::uint32_t relocation_offset = 0;
  std::uint32_t relocation_bytes = 0;
  std::map<std::uint32_t, std::uint32_t> fixups;
  std::map<std::uint32_t, std::string_view> classes;
};

[[noreturn]] void Fail(std::string_view why) {
  throw std::invalid_argument(std::string("BruceBreakable QuickData: ") + std::string(why));
}

std::uint32_t ReadBe32(std::span<const std::byte> bytes, std::size_t at) {
  if (at > bytes.size() || bytes.size() - at < 4u)
    Fail("truncated big-endian u32");
  return (std::uint32_t(std::to_integer<std::uint8_t>(bytes[at])) << 24u) |
      (std::uint32_t(std::to_integer<std::uint8_t>(bytes[at + 1u])) << 16u) |
      (std::uint32_t(std::to_integer<std::uint8_t>(bytes[at + 2u])) << 8u) |
      std::uint32_t(std::to_integer<std::uint8_t>(bytes[at + 3u]));
}

std::int32_t ReadBeI32(std::span<const std::byte> bytes, std::size_t at) {
  return std::bit_cast<std::int32_t>(ReadBe32(bytes, at));
}

float ReadBeFloat(std::span<const std::byte> bytes, std::size_t at) {
  return std::bit_cast<float>(ReadBe32(bytes, at));
}

bool IsSupportedClass(std::string_view name) noexcept {
  return name == "&bruceclasslib_BruceBreakableData" ||
      name == "&bruceclasslib_BruceBreakableStage" ||
      name == "&bruceclasslib_BruceBreakableParticle" ||
      name == "&bruceclasslib_BruceBreakableAlignedParticle" ||
      name == "&bruceclasslib_BruceBreakablePickups" ||
      name == "&bruceclasslib_BruceBreakableBreakForce";
}

std::string_view ReadString(const Envelope& env, std::uint32_t offset) {
  const auto begin = std::size_t(env.relocation_offset) + env.relocation_bytes;
  if (offset < begin || offset >= env.data_bytes)
    Fail("class string target is outside the string arena");
  const auto tail = env.data.subspan(offset, env.data_bytes - offset);
  const auto end = std::find(tail.begin(), tail.end(), std::byte{0});
  if (end == tail.end()) Fail("unterminated class string");
  const auto length = static_cast<std::size_t>(end - tail.begin());
  if (!length || length > 256u) Fail("empty or overlong class string");
  const auto* ptr = reinterpret_cast<const char*>(tail.data());
  return {ptr, length};
}

// Identify the root class before applying the BruceBreakable-specific string
// arena rules. The retail QuickDatas group also contains other valid class
// roots whose relocation table references a subset of the string arena; those
// resources are deliberately opaque to this decoder and must return nullopt.
std::string_view ProbeQuickDataRootClass(std::span<const std::byte> raw) {
  if (raw.size() < kHeaderBytes || raw.size() > kMaxQuickDataBytes)
    Fail("resource length outside bounded QD extent");
  const auto h0 = ReadBe32(raw, 0u);
  const auto h1 = ReadBe32(raw, 4u);
  const auto data_bytes = ReadBe32(raw, 8u);
  const auto footer_offset = ReadBe32(raw, 12u);
  const auto footer_bytes = ReadBe32(raw, 16u);
  const auto flags = ReadBe32(raw, 20u);
  const auto relocation_offset = ReadBe32(raw, 24u);
  const auto relocation_bytes = ReadBe32(raw, 28u);
  const auto reserved0 = ReadBe32(raw, 32u);
  const auto reserved1 = ReadBe32(raw, 36u);
  const std::uint64_t expected_footer =
      (std::uint64_t(kHeaderBytes) + data_bytes + 3u) & ~std::uint64_t{3u};
  if (h0 != 72u || h1 != 72u || flags != 0u || reserved0 != 0u ||
      reserved1 != 0u || footer_offset != expected_footer ||
      std::uint64_t(footer_offset) + footer_bytes != raw.size() ||
      relocation_offset % 4u || relocation_bytes % 8u ||
      std::uint64_t(relocation_offset) + relocation_bytes > data_bytes ||
      footer_bytes % 4u)
    Fail("fixed header or relocation-table extent mismatch");
  for (std::size_t i = kHeaderBytes + data_bytes; i < footer_offset; ++i)
    if (raw[i] != std::byte{0}) Fail("nonzero alignment padding");

  Envelope env{raw, raw.subspan(kHeaderBytes, data_bytes), data_bytes,
               relocation_offset, relocation_bytes, {}, {}};
  std::set<std::uint32_t> sources;
  std::string_view root;
  const auto relocation_end =
      std::size_t(relocation_offset) + relocation_bytes;
  for (std::size_t p = relocation_offset; p < relocation_end; p += 8u) {
    const auto source = ReadBe32(env.data, p);
    const auto target = ReadBe32(env.data, p + 4u);
    if (source % 4u || source > relocation_offset ||
        relocation_offset - source < 4u || target < relocation_end ||
        target >= data_bytes || !sources.insert(source).second)
      Fail("invalid or duplicate class fixup");
    if (source == 0u) root = ReadString(env, target);
  }
  if (sources.empty() || root.empty())
    Fail("root class fixup is absent");
  if (root.front() != '&')
    Fail("root QuickData fixup is not a class name");
  return root;
}

Envelope ParseEnvelope(std::span<const std::byte> raw) {
  if (raw.size() < kHeaderBytes || raw.size() > kMaxQuickDataBytes)
    Fail("resource length outside bounded QD extent");
  const auto h0 = ReadBe32(raw, 0u);
  const auto h1 = ReadBe32(raw, 4u);
  const auto data_bytes = ReadBe32(raw, 8u);
  const auto footer_offset = ReadBe32(raw, 12u);
  const auto footer_bytes = ReadBe32(raw, 16u);
  const auto flags = ReadBe32(raw, 20u);
  const auto relocation_offset = ReadBe32(raw, 24u);
  const auto relocation_bytes = ReadBe32(raw, 28u);
  const auto reserved0 = ReadBe32(raw, 32u);
  const auto reserved1 = ReadBe32(raw, 36u);
  const std::uint64_t expected_footer =
      (std::uint64_t(kHeaderBytes) + data_bytes + 3u) & ~std::uint64_t{3u};
  if (h0 != 72u || h1 != 72u || flags != 0u || reserved0 != 0u || reserved1 != 0u ||
      footer_offset != expected_footer ||
      std::uint64_t(footer_offset) + footer_bytes != raw.size() ||
      relocation_offset % 4u || relocation_bytes % 8u ||
      std::uint64_t(relocation_offset) + relocation_bytes > data_bytes ||
      footer_bytes % 4u)
    Fail("fixed header, relocation table, or footer extent mismatch");
  for (std::size_t i = kHeaderBytes + data_bytes; i < footer_offset; ++i)
    if (raw[i] != std::byte{0}) Fail("nonzero alignment padding");

  Envelope env{raw, raw.subspan(kHeaderBytes, data_bytes), data_bytes,
               relocation_offset, relocation_bytes, {}, {}};
  const auto relocation_end = std::size_t(relocation_offset) + relocation_bytes;
  for (std::size_t p = relocation_offset; p < relocation_end; p += 8u) {
    const auto source = ReadBe32(env.data, p);
    const auto target = ReadBe32(env.data, p + 4u);
    if (source % 4u || source > relocation_offset ||
        relocation_offset - source < 4u || target < relocation_end || target >= data_bytes ||
        !env.fixups.emplace(source, target).second)
      Fail("invalid or duplicate class fixup");
  }
  if (env.fixups.empty()) Fail("missing class fixups");

  std::set<std::uint32_t> string_starts;
  std::set<std::uint32_t> string_targets;
  for (const auto& [source, target] : env.fixups) {
    const auto value = ReadString(env, target);
    string_targets.insert(target);
    env.classes.emplace(source, value);
  }
  std::size_t cursor = relocation_end;
  while (cursor < data_bytes) {
    string_starts.insert(static_cast<std::uint32_t>(cursor));
    const auto value = ReadString(env, static_cast<std::uint32_t>(cursor));
    cursor += value.size() + 1u;
  }
  if (cursor != data_bytes || string_starts != string_targets)
    Fail("string arena is not exactly covered by class fixups");
  return env;
}

bool HasResource(
    const std::map<std::string, std::vector<::hulk::eor::Resource>>& groups,
    std::string_view group, std::uint32_t id) {
  if (!id) return true;
  const auto found = groups.find(std::string(group));
  if (found == groups.end()) return false;
  const auto& records = found->second;
  const auto item = std::lower_bound(records.begin(), records.end(), id,
      [](const ::hulk::eor::Resource& resource, std::uint32_t hash) {
        return resource.hash < hash;
      });
  return item != records.end() && item->hash == id;
}

struct Region final { std::size_t begin; std::size_t end; };

class Decoder final {
 public:
  Decoder(const Envelope& env,
          const std::map<std::string, std::vector<::hulk::eor::Resource>>& index_groups)
      : env_(env), index_groups_(index_groups) {}

  BruceBreakableQuickData Run(std::uint32_t resource_id) {
    if (env_.classes.find(0u) == env_.classes.end() ||
        env_.classes.at(0u) != "&bruceclasslib_BruceBreakableData")
      Fail("root object is not BruceBreakableData");
    Reserve(0u, 60u);
    auto root = ReadData(0u);
    if (seen_objects_.size() != env_.classes.size())
      Fail("unreachable class object in serialization graph");
    std::sort(regions_.begin(), regions_.end(),
        [](const Region& a, const Region& b) { return a.begin < b.begin; });
    std::size_t covered_until = 0u;
    for (const auto& region : regions_) {
      if (region.begin < covered_until || region.end > env_.relocation_offset)
        Fail("object-data ownership ranges overlap or escape the payload");
      const auto gap = env_.data.subspan(covered_until, region.begin - covered_until);
      if (std::ranges::any_of(gap, [](std::byte value) { return value != std::byte{0}; }))
        Fail("nonzero unowned object-data byte");
      covered_until = region.end;
    }
    const auto tail = env_.data.subspan(covered_until,
        std::size_t(env_.relocation_offset) - covered_until);
    if (std::ranges::any_of(tail, [](std::byte value) { return value != std::byte{0}; }))
      Fail("nonzero unowned object-data byte");
    VerifyRelocations();
    root.resource_id = resource_id;
    root.source_bytes = env_.raw.size();
    return root;
  }

 private:
  std::uint32_t U(std::size_t at) const { return ReadBe32(env_.data, at); }
  std::int32_t I(std::size_t at) const { return ReadBeI32(env_.data, at); }
  float F(std::size_t at) const { return ReadBeFloat(env_.data, at); }
  BruceBreakableVec3 V3(std::size_t at) const {
    return {F(at), F(at + 4u), F(at + 8u)};
  }

  void Reserve(std::size_t begin, std::size_t bytes) {
    if (begin % 4u || begin > env_.relocation_offset ||
        bytes == 0u || bytes > std::size_t(env_.relocation_offset) - begin)
      Fail("object or array range outside object-data area");
    const auto end = begin + bytes;
    for (const auto& region : regions_)
      if (!(end <= region.begin || begin >= region.end))
        Fail("overlapping object or array ranges");
    regions_.push_back({begin, end});
  }

  void CheckRef(std::string_view group, std::uint32_t id) const {
    if (!HasResource(index_groups_, group, id))
      Fail("resource reference does not resolve in authenticated USA index");
  }

  void CheckObject(std::size_t at, std::string_view type, std::size_t size) {
    if (at > std::numeric_limits<std::uint32_t>::max() ||
        at > env_.relocation_offset || size > env_.relocation_offset - at)
      Fail("object offset or extent outside object-data area");
    const auto where = static_cast<std::uint32_t>(at);
    const auto type_it = env_.classes.find(where);
    if (type_it == env_.classes.end() || type_it->second != type ||
        !seen_objects_.insert(where).second || U(at) != 0u)
      Fail("object class, ownership, or first-word invariant mismatch");
  }

  template<class T, class F>
  std::vector<T> ReadObjectArray(std::size_t pointer_field,
                                 std::string_view child_type,
                                 std::size_t child_size, F&& read_child) {
    const auto pointer = U(pointer_field);
    if (!pointer) return {};
    if (pointer < 4u || pointer > env_.relocation_offset)
      Fail("object-array pointer outside payload");
    const auto count = U(pointer - 4u);
    if (!count || count > kMaxArrayItems)
      Fail("object-array count outside source bound");
    if (child_size > (std::numeric_limits<std::size_t>::max() - 4u) / count)
      Fail("object-array size overflow");
    Reserve(pointer - 4u, 4u + std::size_t(count) * child_size);
    pointer_fields_.insert(static_cast<std::uint32_t>(pointer_field));
    std::vector<T> values;
    values.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
      const auto at = std::size_t(pointer) + std::size_t(i) * child_size;
      values.push_back(read_child(at, child_type));
    }
    return values;
  }

  std::vector<std::uint32_t> ReadAnimationArray(std::size_t pointer_field) {
    const auto pointer = U(pointer_field);
    if (!pointer) return {};
    if (pointer < 4u || pointer > env_.relocation_offset)
      Fail("animation-array pointer outside payload");
    const auto count = U(pointer - 4u);
    if (!count || count > kMaxArrayItems)
      Fail("animation-array count outside source bound");
    Reserve(pointer - 4u, 4u + std::size_t(count) * 4u);
    pointer_fields_.insert(static_cast<std::uint32_t>(pointer_field));
    std::vector<std::uint32_t> values;
    values.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
      const auto id = U(std::size_t(pointer) + std::size_t(i) * 4u);
      CheckRef("Animations", id);
      values.push_back(id);
    }
    return values;
  }

  BruceBreakableQuickData ReadData(std::size_t at) {
    CheckObject(at, "&bruceclasslib_BruceBreakableData", 60u);
    BruceBreakableQuickData out;
    out.object_type_a = I(at + 4u);
    out.object_type_b = I(at + 8u);
    out.object_type_c = I(at + 12u);
    out.number_of_objects = I(at + 16u);
    out.lod_distance_squared = F(at + 20u);
    out.fixed_when_not_in_motion = U(at + 24u);
    out.can_break_to_pickup = U(at + 28u);
    out.target_priority = I(at + 32u);
    out.weakness = I(at + 36u);
    out.faction = I(at + 40u);
    out.unbroken_skeleton = U(at + 44u);
    out.havok_mopp_override = U(at + 48u);
    CheckRef("Skeletons", out.unbroken_skeleton);
    CheckRef("HavokMopps", out.havok_mopp_override);
    out.animation_ids = ReadAnimationArray(at + 52u);
    out.stages = ReadObjectArray<BruceBreakableStage>(at + 56u,
        "&bruceclasslib_BruceBreakableStage", 92u,
        [this](std::size_t child, std::string_view) { return ReadStage(child); });
    return out;
  }

  BruceBreakableStage ReadStage(std::size_t at) {
    CheckObject(at, "&bruceclasslib_BruceBreakableStage", 92u);
    BruceBreakableStage out;
    out.source_offset = at;
    out.carryable_type = I(at + 4u);
    out.is_throwable = U(at + 8u);
    out.is_attackable = U(at + 12u);
    out.is_weaponizable = U(at + 16u);
    out.health = F(at + 20u);
    out.invincible = U(at + 24u);
    out.is_a_pushover = U(at + 28u);
    out.chain_damage = F(at + 32u);
    out.chain_radius = F(at + 36u);
    out.chain_damage_type = I(at + 40u);
    out.model = U(at + 44u);
    out.havok = U(at + 48u);
    out.instance = U(at + 52u);
    out.main_submodel = U(at + 56u);
    out.disabled_submodel = U(at + 60u);
    out.hit_sound = U(at + 64u);
    out.hit_particle = U(at + 68u);
    out.break_sound = U(at + 72u);
    CheckRef("Models", out.model);
    CheckRef("Havoks", out.havok);
    CheckRef("Sounds", out.hit_sound);
    CheckRef("PclEffects", out.hit_particle);
    CheckRef("Sounds", out.break_sound);
    out.break_particles = ReadObjectArray<BruceBreakableParticle>(at + 76u,
        "&bruceclasslib_BruceBreakableParticle", 20u,
        [this](std::size_t child, std::string_view) { return ReadParticle(child); });
    out.break_aligned_particles = ReadObjectArray<BruceBreakableAlignedParticle>(at + 80u,
        "&bruceclasslib_BruceBreakableAlignedParticle", 40u,
        [this](std::size_t child, std::string_view) { return ReadAlignedParticle(child); });
    out.fragment_carryables = ReadObjectArray<BruceBreakablePickup>(at + 84u,
        "&bruceclasslib_BruceBreakablePickups", 24u,
        [this](std::size_t child, std::string_view) { return ReadPickup(child); });
    out.extra_break_forces = ReadObjectArray<BruceBreakableBreakForce>(at + 88u,
        "&bruceclasslib_BruceBreakableBreakForce", 24u,
        [this](std::size_t child, std::string_view) { return ReadBreakForce(child); });
    return out;
  }

  BruceBreakableParticle ReadParticle(std::size_t at) {
    CheckObject(at, "&bruceclasslib_BruceBreakableParticle", 20u);
    BruceBreakableParticle out{U(at + 4u), U(at + 8u), U(at + 12u), U(at + 16u)};
    CheckRef("PclEffects", out.break_particle);
    return out;
  }

  BruceBreakableAlignedParticle ReadAlignedParticle(std::size_t at) {
    CheckObject(at, "&bruceclasslib_BruceBreakableAlignedParticle", 40u);
    BruceBreakableAlignedParticle out;
    out.break_particle = U(at + 4u);
    out.break_particle_limpet = U(at + 8u);
    out.is_mortal = U(at + 12u);
    out.position_offset = V3(at + 16u);
    out.direction = V3(at + 28u);
    CheckRef("PclEffects", out.break_particle);
    return out;
  }

  BruceBreakablePickup ReadPickup(std::size_t at) {
    CheckObject(at, "&bruceclasslib_BruceBreakablePickups", 24u);
    BruceBreakablePickup out;
    out.submodel = U(at + 4u);
    out.carryable_type = I(at + 8u);
    out.break_sound = U(at + 12u);
    out.break_particle = U(at + 16u);
    out.is_weaponizable = U(at + 20u);
    CheckRef("Sounds", out.break_sound);
    CheckRef("PclEffects", out.break_particle);
    return out;
  }

  BruceBreakableBreakForce ReadBreakForce(std::size_t at) {
    CheckObject(at, "&bruceclasslib_BruceBreakableBreakForce", 24u);
    return {U(at + 4u), V3(at + 8u), U(at + 20u)};
  }

  void VerifyRelocations() const {
    const auto footer_begin = std::size_t(ReadBe32(env_.raw, 12u));
    const auto footer = env_.raw.subspan(footer_begin,
        ReadBe32(env_.raw, 16u));
    if (footer.size() < 12u || footer.size() % 4u)
      Fail("relocation descriptor footer is too short");
    const auto fixup_count = env_.relocation_bytes;
    const auto prefix_count = ReadBe32(footer, 0u);
    const auto prefix_offset = ReadBe32(footer, 4u);
    if (prefix_count != fixup_count + 1u || prefix_offset != env_.relocation_offset)
      Fail("relocation footer prefix differs from fixup table");
    std::set<std::uint32_t> expected;
    for (std::uint32_t lane = env_.relocation_offset;
         lane < env_.relocation_offset + env_.relocation_bytes; lane += 4u)
      expected.insert(lane);
    expected.insert(pointer_fields_.begin(), pointer_fields_.end());
    std::set<std::uint32_t> seen;
    std::size_t cursor = 0u;
    while (cursor < footer.size()) {
      const auto token = ReadBe32(footer, cursor);
      cursor += 4u;
      const auto kind = token & 3u;
      std::uint32_t count = kind ? kind : 1u;
      std::uint32_t offset = token & ~3u;
      if (kind == 1u) {
        count = token >> 2u;
        if (cursor >= footer.size()) Fail("truncated relocation run");
        offset = ReadBe32(footer, cursor);
        cursor += 4u;
      }
      if (!count || offset % 4u || count > expected.size())
        Fail("invalid relocation run descriptor");
      for (std::uint64_t lane = offset;
           lane < std::uint64_t(offset) + std::uint64_t(count) * 4u; lane += 4u) {
        if (lane > std::numeric_limits<std::uint32_t>::max())
          Fail("relocation run overflows 32-bit lane addressing");
        const auto value = static_cast<std::uint32_t>(lane);
        if (!expected.contains(value) || !seen.insert(value).second)
          Fail("relocation descriptor duplicates or invents a lane");
      }
    }
    if (seen != expected) {
      std::string detail = "relocation coverage mismatch expected=" +
          std::to_string(expected.size()) + " seen=" + std::to_string(seen.size()) +
          " pointerSlots=" + std::to_string(pointer_fields_.size());
      for (const auto value : expected)
        if (!seen.contains(value)) detail += " missing=" + std::to_string(value);
      for (const auto value : seen)
        if (!expected.contains(value)) detail += " extra=" + std::to_string(value);
      Fail(detail);
    }
  }

  const Envelope& env_;
  const std::map<std::string, std::vector<::hulk::eor::Resource>>& index_groups_;
  std::vector<Region> regions_;
  std::set<std::uint32_t> seen_objects_;
  std::set<std::uint32_t> pointer_fields_;
};
}  // namespace

std::optional<BruceBreakableQuickData> DecodeBruceBreakableQuickData(
    std::span<const std::byte> raw,
    const std::map<std::string, std::vector<::hulk::eor::Resource>>& index_groups,
    std::uint32_t resource_id) {
  if (resource_id == 0u)
    Fail("outer QuickDatas resource ID must be nonzero");
  const auto quickdatas = index_groups.find("QuickDatas");
  if (quickdatas == index_groups.end())
    Fail("authenticated USA index has no QuickDatas group");
  const auto& resources = quickdatas->second;
  const auto indexed = std::lower_bound(resources.begin(), resources.end(), resource_id,
      [](const ::hulk::eor::Resource& resource, std::uint32_t hash) {
        return resource.hash < hash;
      });
  if (indexed == resources.end() || indexed->hash != resource_id ||
      indexed->size != raw.size())
    Fail("outer QuickDatas resource ID or indexed extent does not match payload");
  const auto root_class = ProbeQuickDataRootClass(raw);
  if (root_class != "&bruceclasslib_BruceBreakableData") return std::nullopt;
  // Matching roots receive the complete strict class/object/string/relocation
  // validation. Non-matching roots stay opaque; their other valid string
  // references are not mistaken for BruceBreakable class objects.
  const auto env = ParseEnvelope(raw);
  const auto root = env.classes.find(0u);
  if (root == env.classes.end() ||
      root->second != "&bruceclasslib_BruceBreakableData")
    Fail("root class changed between QuickData probe and strict decode");
  for (const auto& [offset, type] : env.classes) {
    (void)offset;
    if (!IsSupportedClass(type)) Fail("unsupported class in BruceBreakable object graph");
  }
  return Decoder(env, index_groups).Run(resource_id);
}

std::vector<BruceBreakableQuickData> DecodeBruceBreakableQuickDataGroup(
    const OwnedDatasetDocument& document,
    const std::map<std::string, std::vector<::hulk::eor::Resource>>& index_groups) {
  const auto group = std::find_if(document.groups.begin(), document.groups.end(),
      [](const ::hulk::eor::dataset::Group& candidate) {
        return candidate.name == "QuickDatas";
      });
  if (group == document.groups.end()) return {};

  std::vector<BruceBreakableQuickData> decoded;
  decoded.reserve(group->records.size());
  for (const auto& record : group->records) {
    const auto body = document.BodyBytes(record);
    auto item = DecodeBruceBreakableQuickData(body, index_groups, record.resource_id);
    if (item) decoded.push_back(std::move(*item));
  }
  return decoded;
}


std::vector<std::uint32_t> CollectBruceBreakableModelResourceHashes(
    std::span<const BruceBreakableQuickData> records) {
  std::vector<std::uint32_t> hashes;
  std::unordered_set<std::uint32_t> seen;
  for(const auto& record:records) {
    if(!record.resource_id)
      Fail("decoded BruceBreakable record has no authenticated outer resource ID");
    for(const auto& stage:record.stages) {
      if(!stage.model)continue;
      if(seen.insert(stage.model).second)
        hashes.push_back(stage.model);
    }
  }
  return hashes;
}

std::vector<BruceBreakableHavokResourceReference>
CollectBruceBreakableHavokResourceReferences(
    std::span<const BruceBreakableQuickData> records) {
  std::vector<BruceBreakableHavokResourceReference> references;
  std::unordered_set<std::uint64_t> seen;
  const auto add=[&](hulk::eor::havok::DatasetPackfileKind kind,
                     std::uint32_t hash) {
    if(!hash)return;
    const auto key=(std::uint64_t(static_cast<std::uint8_t>(kind))<<32u)|hash;
    if(seen.insert(key).second)
      references.push_back({kind,hash});
  };
  for(const auto& record:records) {
    if(!record.resource_id)
      Fail("decoded BruceBreakable record has no authenticated outer resource ID");
    add(hulk::eor::havok::DatasetPackfileKind::HavokMopp,
        record.havok_mopp_override);
    for(const auto& stage:record.stages)
      add(hulk::eor::havok::DatasetPackfileKind::Havok,stage.havok);
  }
  return references;
}

}  // namespace hulk::eor::dataset
