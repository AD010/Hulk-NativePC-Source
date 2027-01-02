#pragma once
#include "eor_dataset_reference_list.h"
#include "eor_archive.h"
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hulk::eor::dataset {
struct ResolvedDatasetResourceReference final {
  std::uint32_t resource_id=0;
  std::optional<Resource> indexed_resource;
};
struct ResolvedDatasetOwnerReferences final {
  std::string source_owner_name;
  std::string indexed_group_name;
  std::vector<ResolvedDatasetResourceReference> references;
};
struct ResolvedDatasetReferenceGraph final {
  std::string source_resource_name;
  std::vector<ResolvedDatasetOwnerReferences> owners;
  std::size_t total_references=0;
};

// Resolve reference-only Dataset owner blocks against the exact authenticated
// USA INDEX. Preserve source order, duplicates and null IDs. Nonzero IDs must
// exist in the matching group; this does not fabricate class bodies/placements.
[[nodiscard]] ResolvedDatasetReferenceGraph ResolveDatasetReferenceGraph(
    const DatasetReferenceDocument& source,
    const std::map<std::string,std::vector<Resource>>& authenticated_groups);

// Extract unique, non-null resource hashes from one already-resolved INDEX group.
// Source order is preserved; this returns asset references only, never placements.
[[nodiscard]] std::vector<std::uint32_t> CollectResolvedDatasetGroupResourceHashes(
    const ResolvedDatasetReferenceGraph& graph,std::string_view indexed_group_name);
} // namespace hulk::eor::dataset
