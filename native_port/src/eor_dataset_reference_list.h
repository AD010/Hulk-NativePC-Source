#pragma once

#include "eor_dataset_deflate.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace hulk::eor::dataset {

struct DatasetReferenceLimits {
  std::size_t max_payload_bytes = 256u * 1024u * 1024u;
  std::size_t max_owner_blocks = 131072u;
  std::size_t max_total_references = 131072u;
  std::size_t max_owner_name_bytes = 127u;
};

struct DatasetOwnerReferences final {
  std::string owner_name;
  std::vector<std::uint32_t> resource_ids;
};

struct DatasetReferenceDocument final {
  std::string resource_name;
  std::vector<DatasetOwnerReferences> owners;
  std::size_t total_references = 0u;
};

// USA 826719A0: each owner block is NUL-terminated ASCII name,
// BE32 reference count, then that many BE32 resource hashes.
// mode==2 and declared_group_count (the second header word) are preconditions.
[[nodiscard]] DatasetReferenceDocument ParseDatasetReferenceList(
    const DecodedDatasetResource& resource,
    const DatasetReferenceLimits& limits = {});

}  // namespace hulk::eor::dataset
