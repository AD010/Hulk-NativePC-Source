#include "eor_dataset_reference_list.h"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

using namespace hulk::eor::dataset;

namespace {
void AppendBe32(std::vector<std::byte>& out, std::uint32_t value) {
  out.push_back(static_cast<std::byte>(value >> 24u));
  out.push_back(static_cast<std::byte>(value >> 16u));
  out.push_back(static_cast<std::byte>(value >> 8u));
  out.push_back(static_cast<std::byte>(value));
}
void AppendName(std::vector<std::byte>& out, std::string_view name) {
  for (const char c : name)
    out.push_back(static_cast<std::byte>(static_cast<unsigned char>(c)));
  out.push_back(std::byte{0});
}
void MustThrow(const std::function<void()>& action) {
  bool threw = false;
  try { action(); } catch (const std::exception&) { threw = true; }
  assert(threw);
}
DecodedDatasetResource Fixture() {
  DecodedDatasetResource resource;
  resource.resource_name = "_mode2_references_";
  resource.mode = 2u;
  resource.block_capacity = 65536u;
  resource.declared_group_count = 3u;
  AppendName(resource.group_stream, "models");
  AppendBe32(resource.group_stream, 3u);
  AppendBe32(resource.group_stream, 0x11223344u);
  AppendBe32(resource.group_stream, 0x55667788u);
  AppendBe32(resource.group_stream, 0x11223344u); // preserve duplicate references
  AppendName(resource.group_stream, "quickdatas");
  AppendBe32(resource.group_stream, 1u);
  AppendBe32(resource.group_stream, 0xAABBCCDDu);
  AppendName(resource.group_stream, "havoks");
  AppendBe32(resource.group_stream, 0u);
  return resource;
}
}

int main() {
  const auto resource = Fixture();
  const auto parsed = ParseDatasetReferenceList(resource);
  assert(parsed.resource_name == "_mode2_references_");
  assert(parsed.owners.size() == 3u);
  assert(parsed.total_references == 4u);
  assert(parsed.owners[0].owner_name == "models");
  assert(parsed.owners[0].resource_ids.size() == 3u);
  assert(parsed.owners[0].resource_ids[0] == 0x11223344u);
  assert(parsed.owners[0].resource_ids[1] == 0x55667788u);
  assert(parsed.owners[0].resource_ids[2] == 0x11223344u);
  assert(parsed.owners[1].owner_name == "quickdatas");
  assert(parsed.owners[1].resource_ids[0] == 0xAABBCCDDu);
  assert(parsed.owners[2].owner_name == "havoks");
  assert(parsed.owners[2].resource_ids.empty());

  auto wrong_mode = resource;
  wrong_mode.mode = 1u;
  MustThrow([&] { (void)ParseDatasetReferenceList(wrong_mode); });
  auto truncated = resource;
  truncated.group_stream.pop_back();
  MustThrow([&] { (void)ParseDatasetReferenceList(truncated); });
  auto trailing = resource;
  trailing.group_stream.push_back(std::byte{0});
  MustThrow([&] { (void)ParseDatasetReferenceList(trailing); });
  auto too_many_owners = resource;
  too_many_owners.declared_group_count++;
  MustThrow([&] { (void)ParseDatasetReferenceList(too_many_owners); });
  DatasetReferenceLimits limits;
  limits.max_total_references = 3u;
  MustThrow([&] { (void)ParseDatasetReferenceList(resource, limits); });
  limits = {};
  limits.max_owner_name_bytes = 4u;
  MustThrow([&] { (void)ParseDatasetReferenceList(resource, limits); });
  auto bad_name = resource;
  bad_name.group_stream[0] = std::byte{0x01};
  MustThrow([&] { (void)ParseDatasetReferenceList(bad_name); });
  auto empty_name = resource;
  empty_name.group_stream[0] = std::byte{0};
  MustThrow([&] { (void)ParseDatasetReferenceList(empty_name); });
  auto huge_count = resource;
  huge_count.group_stream[7] = std::byte{0xff};
  huge_count.group_stream[8] = std::byte{0xff};
  huge_count.group_stream[9] = std::byte{0xff};
  huge_count.group_stream[10] = std::byte{0xff};
  MustThrow([&] { (void)ParseDatasetReferenceList(huge_count); });
  return 0;
}
