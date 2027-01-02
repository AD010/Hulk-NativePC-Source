#pragma once

#include "eor_bruce_breakable_quickdata.h"
#include "eor_native_dataset_reference_resolver.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

namespace hulk::eor::dataset {

// Merge the two Dataset model sources whose schemas are currently admitted:
// mode-2 reference-list owners mapped through authenticated INDEX groups, and
// the six typed BruceBreakable QuickData classes. The input QuickData records
// must come from DecodeBruceBreakableQuickDataGroup for this same Dataset and
// index. Results preserve source order: generic Models references first,
// then new stage.model references. This returns asset IDs, never placements.
[[nodiscard]] inline std::vector<std::uint32_t>
CollectKnownDatasetModelAssetHashes(
    const OwnedDatasetDocument& document,
    const std::map<std::string,std::vector<::hulk::eor::Resource>>& index_groups,
    std::span<const BruceBreakableQuickData> breakables,
    const DatasetReferenceLimits& reference_limits={}) {
  std::vector<std::uint32_t> hashes;
  std::unordered_set<std::uint32_t> seen;

  if(document.resource.mode==2u) {
    const auto source=ParseDatasetReferenceList(document.resource,reference_limits);
    const auto graph=ResolveDatasetReferenceGraph(source,index_groups);
    auto models=CollectResolvedDatasetGroupResourceHashes(graph,"Models");
    for(const auto hash:models)
      if(seen.insert(hash).second)hashes.push_back(hash);
  }

  const auto models=index_groups.find("Models");
  const auto quickdatas=index_groups.find("QuickDatas");
  for(const auto& record:breakables) {
    if(!record.resource_id || quickdatas==index_groups.end())
      throw std::invalid_argument(
          "BruceBreakable model references require an authenticated QuickDatas resource ID");
    const auto indexed_quickdata=std::lower_bound(
        quickdatas->second.begin(),quickdatas->second.end(),record.resource_id,
        [](const ::hulk::eor::Resource& resource,std::uint32_t value) {
          return resource.hash<value;
        });
    if(indexed_quickdata==quickdatas->second.end() ||
       indexed_quickdata->hash!=record.resource_id ||
       indexed_quickdata->size!=record.source_bytes || !record.source_bytes)
      throw std::invalid_argument(
          "BruceBreakable QuickData identity or extent differs from authenticated USA INDEX");
    for(const auto& stage:record.stages) {
      const auto hash=stage.model;
      if(!hash || seen.contains(hash))continue;
      if(models==index_groups.end())
        throw std::invalid_argument(
            "BruceBreakable model reference has no authenticated Models group");
      const auto found=std::lower_bound(models->second.begin(),models->second.end(),hash,
          [](const ::hulk::eor::Resource& resource,std::uint32_t value) {
            return resource.hash<value;
          });
      if(found==models->second.end() || found->hash!=hash || !found->size ||
         found->reserved)
        throw std::invalid_argument(
            "BruceBreakable stage.model is not present in the authenticated USA Models index");
      if(seen.insert(hash).second)hashes.push_back(hash);
    }
  }
  return hashes;
}

} // namespace hulk::eor::dataset
