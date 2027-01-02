#pragma once

#include "eor_bruce_breakable_quickdata.h"
#include "eor_native_dataset_reference_resolver.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace hulk::eor::dataset {

// Reference-only mode 2 has no named-group OwnedDatasetDocument. Decode its
// owner list directly from the one authenticated envelope, resolve it against
// the paired USA index, then extract only the requested Models group.
[[nodiscard]] inline std::vector<std::uint32_t>
CollectMode2DatasetModelAssetHashes(
    const DecodedDatasetResource& resource,
    const std::map<std::string,std::vector<::hulk::eor::Resource>>& index_groups,
    const DatasetReferenceLimits& reference_limits={}) {
  if(resource.mode!=2u)
    throw std::invalid_argument("Dataset mode-2 model collector requires reference-only mode");
  const auto source=ParseDatasetReferenceList(resource,reference_limits);
  const auto graph=ResolveDatasetReferenceGraph(source,index_groups);
  return CollectResolvedDatasetGroupResourceHashes(graph,"Models");
}

// Merge the named-group model sources whose schemas are currently admitted:
// direct Models records and the six typed BruceBreakable QuickData classes.
// The input QuickData records must come from DecodeBruceBreakableQuickDataGroup
// for this same Dataset and index. Results preserve source order: direct Models
// records first, then new stage.model references. This returns asset IDs,
// never placements. Reference-only mode 2 uses the separate collector above.
[[nodiscard]] inline std::vector<std::uint32_t>
CollectKnownDatasetModelAssetHashes(
    const OwnedDatasetDocument& document,
    const std::map<std::string,std::vector<::hulk::eor::Resource>>& index_groups,
    std::span<const BruceBreakableQuickData> breakables) {
  if(document.resource.mode>=2u)
    throw std::invalid_argument(
        "Named-group Dataset model collector cannot consume reference-only/no-body modes");
  std::vector<std::uint32_t> hashes;
  std::unordered_set<std::uint32_t> seen;
  const auto equal_group=[](std::string_view a,std::string_view b) {
    if(a.size()!=b.size())return false;
    for(std::size_t i=0;i<a.size();++i) {
      auto x=static_cast<unsigned char>(a[i]);
      auto y=static_cast<unsigned char>(b[i]);
      if(x>='A'&&x<='Z')x=static_cast<unsigned char>(x+('a'-'A'));
      if(y>='A'&&y<='Z')y=static_cast<unsigned char>(y+('a'-'A'));
      if(x!=y)return false;
    }
    return true;
  };
  const auto find_unique_index_group=[&](
      std::string_view group_name)
      -> const std::vector<::hulk::eor::Resource>* {
    const std::vector<::hulk::eor::Resource>* found=nullptr;
    for(const auto& [name,records]:index_groups) {
      if(!equal_group(name,group_name))continue;
      if(found)
        throw std::invalid_argument(
            "Authenticated USA index has ambiguous case-insensitive resource groups");
      found=&records;
    }
    return found;
  };
  const auto validate_index_group=[](
      const std::vector<::hulk::eor::Resource>& records) {
    if(records.empty() ||
       !std::is_sorted(records.begin(),records.end(),
          [](const auto& a,const auto& b){return a.hash<b.hash;}))
      throw std::invalid_argument(
          "Authenticated USA index group is empty or unsorted by resource hash");
    for(std::size_t i=0;i<records.size();++i) {
      if(!records[i].hash || records[i].reserved ||
         (i && records[i-1u].hash==records[i].hash))
        throw std::invalid_argument(
            "Authenticated USA index group has null, duplicate or reserved identities");
    }
  };
  const auto* indexed_models=find_unique_index_group("Models");
  if(indexed_models)validate_index_group(*indexed_models);
  const auto* indexed_quickdatas=find_unique_index_group("QuickDatas");
  if(indexed_quickdatas && !breakables.empty())
    validate_index_group(*indexed_quickdatas);

  // Named-group Dataset variants carry embedded resource records. A direct
  // Models group is an independently source-authenticated model list after
  // its ID, exact body extent and backing bytes are checked against INDEX.IND.
  bool found_named_models=false;
  for(const auto& group:document.groups) {
    if(!equal_group(group.name,"Models"))continue;
    if(found_named_models || !indexed_models)
      throw std::invalid_argument("Dataset Models group has no unique authenticated USA index");
    found_named_models=true;
    for(const auto& record:group.records) {
      if(!record.resource_id)
        throw std::invalid_argument("Dataset Models group contains a null resource ID");
      const auto found=std::lower_bound(indexed_models->begin(),indexed_models->end(),
          record.resource_id,[](const ::hulk::eor::Resource& resource,std::uint32_t value) {
            return resource.hash<value;
          });
      if(found==indexed_models->end() || found->hash!=record.resource_id ||
         !found->size || found->size!=record.body_size || found->reserved)
        throw std::invalid_argument(
            "Dataset Models record identity or extent differs from authenticated USA INDEX");
      (void)document.BodyBytes(record);
      if(seen.insert(record.resource_id).second)
        hashes.push_back(record.resource_id);
    }
  }

  for(const auto& record:breakables) {
    if(!record.resource_id || !indexed_quickdatas)
      throw std::invalid_argument(
          "BruceBreakable model references require an authenticated QuickDatas resource ID");
    const auto indexed_quickdata=std::lower_bound(
        indexed_quickdatas->begin(),indexed_quickdatas->end(),record.resource_id,
        [](const ::hulk::eor::Resource& resource,std::uint32_t value) {
          return resource.hash<value;
        });
    if(indexed_quickdata==indexed_quickdatas->end() ||
       indexed_quickdata->hash!=record.resource_id ||
       indexed_quickdata->size!=record.source_bytes || !record.source_bytes)
      throw std::invalid_argument(
          "BruceBreakable QuickData identity or extent differs from authenticated USA INDEX");
    for(const auto& stage:record.stages) {
      const auto hash=stage.model;
      if(!hash || seen.contains(hash))continue;
      if(!indexed_models)
        throw std::invalid_argument(
            "BruceBreakable model reference has no authenticated Models group");
      const auto found=std::lower_bound(indexed_models->begin(),indexed_models->end(),hash,
          [](const ::hulk::eor::Resource& resource,std::uint32_t value) {
            return resource.hash<value;
          });
      if(found==indexed_models->end() || found->hash!=hash || !found->size ||
         found->reserved)
        throw std::invalid_argument(
            "BruceBreakable stage.model is not present in the authenticated USA Models index");
      if(seen.insert(hash).second)hashes.push_back(hash);
    }
  }
  return hashes;
}

} // namespace hulk::eor::dataset
