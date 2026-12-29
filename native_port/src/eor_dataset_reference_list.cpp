#include "eor_dataset_reference_list.h"

#include <algorithm>
#include <stdexcept>
#include <string_view>

namespace hulk::eor::dataset {
namespace {

[[noreturn]] void Fail(std::string_view message) {
  throw std::invalid_argument(std::string(message));
}

std::uint32_t ReadBe32(std::span<const std::byte> bytes, std::size_t offset) {
  if (offset > bytes.size() || bytes.size() - offset < 4u)
    Fail("Dataset reference list: truncated 32-bit field");
  return (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset])) << 24u) |
      (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset + 1u])) << 16u) |
      (std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset + 2u])) << 8u) |
      std::uint32_t(std::to_integer<std::uint8_t>(bytes[offset + 3u]));
}

std::string ReadOwnerName(std::span<const std::byte> bytes,
                          std::size_t& offset,
                          std::size_t maximum) {
  if (offset >= bytes.size())
    Fail("Dataset reference list: owner name is missing");
  const auto remaining = bytes.size() - offset;
  const auto scan = maximum >= remaining ? remaining : maximum + 1u;
  std::size_t length = 0u;
  bool terminated = false;
  for (; length < scan; ++length) {
    const auto c = std::to_integer<std::uint8_t>(bytes[offset + length]);
    if (c == 0u) {
      terminated = true;
      break;
    }
    if (c < 0x20u || c > 0x7eu)
      Fail("Dataset reference list: owner name is not printable ASCII");
  }
  if (!terminated || length == 0u || length > maximum)
    Fail("Dataset reference list: invalid or unterminated owner name");
  std::string result(reinterpret_cast<const char*>(bytes.data() + offset), length);
  offset += length + 1u;
  return result;
}

}  // namespace

DatasetReferenceDocument ParseDatasetReferenceList(
    const DecodedDatasetResource& resource,
    const DatasetReferenceLimits& limits) {
  if (resource.mode != 2u)
    Fail("Dataset reference list: resource is not in source mode 2");
  if (limits.max_payload_bytes == 0u || limits.max_owner_blocks == 0u ||
      limits.max_total_references == 0u || limits.max_owner_name_bytes == 0u)
    Fail("Dataset reference list: invalid zero parse limit");
  if (resource.group_stream.size() > limits.max_payload_bytes)
    Fail("Dataset reference list: payload exceeds configured limit");
  if (resource.declared_group_count > limits.max_owner_blocks)
    Fail("Dataset reference list: owner block count exceeds configured limit");

  DatasetReferenceDocument result;
  result.resource_name = resource.resource_name;
  result.owners.reserve(resource.declared_group_count);
  std::size_t offset = 0u;
  for (std::uint32_t i = 0u; i < resource.declared_group_count; ++i) {
    DatasetOwnerReferences owner;
    owner.owner_name = ReadOwnerName(
        resource.group_stream, offset, limits.max_owner_name_bytes);
    const auto count = ReadBe32(resource.group_stream, offset);
    offset += 4u;
    if (result.total_references > limits.max_total_references ||
        count > limits.max_total_references - result.total_references)
      Fail("Dataset reference list: total reference count exceeds configured limit");
    if (offset > resource.group_stream.size() ||
        static_cast<std::size_t>(count) >
            (resource.group_stream.size() - offset) / 4u)
      Fail("Dataset reference list: reference array exceeds remaining payload");
    owner.resource_ids.reserve(count);
    for (std::uint32_t j = 0u; j < count; ++j) {
      owner.resource_ids.push_back(ReadBe32(resource.group_stream, offset));
      offset += 4u;
    }
    result.total_references += count;
    result.owners.push_back(std::move(owner));
  }
  if (offset != resource.group_stream.size())
    Fail("Dataset reference list: trailing bytes after declared owner blocks");
  return result;
}

}  // namespace hulk::eor::dataset
