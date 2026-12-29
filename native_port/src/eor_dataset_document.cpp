#include "eor_dataset_document.h"

#include <stdexcept>
#include <utility>

namespace hulk::eor::dataset {

std::span<const std::byte> OwnedDatasetDocument::BodyBytes(
    const Record& record) const {
  const auto offset = record.body_offset;
  const auto size = static_cast<std::size_t>(record.body_size);
  if (offset > resource.group_stream.size() ||
      size > resource.group_stream.size() - offset)
    throw std::out_of_range(
        "Owned Dataset record body is outside its decoded resource storage");
  return std::span<const std::byte>(resource.group_stream).subspan(offset, size);
}

OwnedDatasetDocument OwnDatasetDocument(
    DecodedDatasetResource resource,
    ByteOrder byte_order,
    const ParseLimits& limits) {
  auto document = ParseDatasetGroups(resource, byte_order, limits);
  OwnedDatasetDocument result;
  result.resource = std::move(resource);
  result.groups = std::move(document.groups);
  return result;
}

}  // namespace hulk::eor::dataset
