#pragma once

#include "eor_archive.h"
#include "eor_dataset_deflate.h"

#include <map>
#include <span>
#include <string>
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

// Bind parsed group/resource framing to the exact authenticated USA INDEX.IND.
// This proves IDs and byte extents without interpreting opaque class bodies.
// Each Index::Decode group vector is strictly ascending by resource hash.
// Keep that authenticated ordering when looking up each embedded record.
void ValidateDatasetDocumentAgainstIndexGroups(
    const OwnedDatasetDocument& document,
    const std::map<std::string, std::vector<::hulk::eor::Resource>>& index_groups);

}  // namespace hulk::eor::dataset
