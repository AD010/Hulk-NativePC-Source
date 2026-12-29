#pragma once

#include "eor_dataset_deflate.h"

#include <span>
#include <vector>

namespace hulk::eor::dataset {

struct OwnedDatasetDocument final {
  DecodedDatasetResource resource;
  std::vector<Group> groups;

  [[nodiscard]] std::span<const std::byte> BodyBytes(
      const Record& record) const;
};

[[nodiscard]] OwnedDatasetDocument OwnDatasetDocument(
    DecodedDatasetResource resource,
    ByteOrder byte_order = ByteOrder::BigEndian,
    const ParseLimits& limits = {});

}  // namespace hulk::eor::dataset
