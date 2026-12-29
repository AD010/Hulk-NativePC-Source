#include "eor_dataset_document.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

using namespace hulk::eor::dataset;

namespace {
void Be32(std::vector<std::byte>& out, std::uint32_t value) {
  out.push_back(static_cast<std::byte>(value >> 24u));
  out.push_back(static_cast<std::byte>(value >> 16u));
  out.push_back(static_cast<std::byte>(value >> 8u));
  out.push_back(static_cast<std::byte>(value));
}

OwnedDatasetDocument Fixture() {
  DecodedDatasetResource resource;
  resource.resource_name = "native_owned_dataset_fixture";
  resource.mode = 1u;
  resource.declared_group_count = 2u;
  const std::array body_a{std::byte{0x10}, std::byte{0x20}, std::byte{0x30}};
  const std::array body_b{std::byte{0xaa}, std::byte{0xbb}};
  for (const char c : std::string_view("Objects"))
    resource.group_stream.push_back(static_cast<std::byte>(c));
  resource.group_stream.push_back(std::byte{0});
  Be32(resource.group_stream, 1u);
  Be32(resource.group_stream, 0x12345678u);
  Be32(resource.group_stream, static_cast<std::uint32_t>(body_a.size()));
  Be32(resource.group_stream, 0x01020304u);
  resource.group_stream.insert(resource.group_stream.end(), body_a.begin(), body_a.end());
  for (const char c : std::string_view("QuickDatas"))
    resource.group_stream.push_back(static_cast<std::byte>(c));
  resource.group_stream.push_back(std::byte{0});
  Be32(resource.group_stream, 1u);
  Be32(resource.group_stream, 0x87654321u);
  Be32(resource.group_stream, static_cast<std::uint32_t>(body_b.size()));
  Be32(resource.group_stream, 0xaabbccddu);
  resource.group_stream.insert(resource.group_stream.end(), body_b.begin(), body_b.end());
  return OwnDatasetDocument(std::move(resource));
}

void Check(bool condition) { assert(condition); }
}

int main() {
  auto parsed = Fixture();
  Check(parsed.resource.resource_name == "native_owned_dataset_fixture");
  Check(parsed.groups.size() == 2u);
  Check(parsed.groups[0].name == "Objects");
  Check(parsed.groups[1].name == "QuickDatas");
  Check(parsed.groups[0].records.size() == 1u);
  Check(parsed.groups[1].records.size() == 1u);
  std::map<std::string, std::vector<::hulk::eor::Resource>> index_groups;
  index_groups["Objects"].push_back({0x12345678u, 0x1000u, 3u, 0u});
  index_groups["QuickDatas"].push_back({0x87654321u, 0x2000u, 2u, 0u});
  ValidateDatasetDocumentAgainstIndexGroups(parsed, index_groups);

  auto mixed_case_index = index_groups;
  mixed_case_index.clear();
  mixed_case_index["objects"].push_back({0x12345678u, 0x1000u, 3u, 0u});
  mixed_case_index["quickdatas"].push_back({0x87654321u, 0x2000u, 2u, 0u});
  ValidateDatasetDocumentAgainstIndexGroups(parsed, mixed_case_index);

  auto ambiguous_group_names = index_groups;
  ambiguous_group_names["OBJECTS"] = index_groups["Objects"];
  bool ambiguous_group_rejected = false;
  try { ValidateDatasetDocumentAgainstIndexGroups(parsed, ambiguous_group_names); }
  catch (const std::invalid_argument&) { ambiguous_group_rejected = true; }
  Check(ambiguous_group_rejected);

  auto missing_group = index_groups;
  missing_group.erase("QuickDatas");
  bool missing_group_rejected = false;
  try { ValidateDatasetDocumentAgainstIndexGroups(parsed, missing_group); }
  catch (const std::invalid_argument&) { missing_group_rejected = true; }
  Check(missing_group_rejected);

  auto missing_id = index_groups;
  missing_id["Objects"][0].hash = 0x11111111u;
  bool missing_id_rejected = false;
  try { ValidateDatasetDocumentAgainstIndexGroups(parsed, missing_id); }
  catch (const std::invalid_argument&) { missing_id_rejected = true; }
  Check(missing_id_rejected);

  auto wrong_extent = index_groups;
  wrong_extent["QuickDatas"][0].size = 3u;
  bool wrong_extent_rejected = false;
  try { ValidateDatasetDocumentAgainstIndexGroups(parsed, wrong_extent); }
  catch (const std::invalid_argument&) { wrong_extent_rejected = true; }
  Check(wrong_extent_rejected);

  auto duplicate_id = index_groups;
  duplicate_id["Objects"].push_back({0x12345678u, 0x3000u, 3u, 0u});
  bool ambiguous_id_rejected = false;
  try { ValidateDatasetDocumentAgainstIndexGroups(parsed, duplicate_id); }
  catch (const std::invalid_argument&) { ambiguous_id_rejected = true; }
  Check(ambiguous_id_rejected);
  const std::array expected_a{std::byte{0x10}, std::byte{0x20}, std::byte{0x30}};
  const std::array expected_b{std::byte{0xaa}, std::byte{0xbb}};
  Check(std::ranges::equal(parsed.BodyBytes(parsed.groups[0].records[0]), expected_a));
  Check(std::ranges::equal(parsed.BodyBytes(parsed.groups[1].records[0]), expected_b));

  auto moved = std::move(parsed);
  Check(std::ranges::equal(moved.BodyBytes(moved.groups[0].records[0]), expected_a));
  moved.resource.group_stream.resize(moved.resource.group_stream.size() + 1024u,
                                     std::byte{0x5a});
  Check(std::ranges::equal(moved.BodyBytes(moved.groups[1].records[0]), expected_b));

  auto invalid = moved.groups[0].records[0];
  invalid.body_offset = moved.resource.group_stream.size();
  bool threw = false;
  try { (void)moved.BodyBytes(invalid); }
  catch (const std::out_of_range&) { threw = true; }
  Check(threw);

  DecodedDatasetResource empty;
  empty.mode = 0u;
  auto empty_owned = OwnDatasetDocument(std::move(empty));
  Check(empty_owned.groups.empty());
  return 0;
}
