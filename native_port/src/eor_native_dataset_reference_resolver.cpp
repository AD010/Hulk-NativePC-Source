#include "eor_native_dataset_reference_resolver.h"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <unordered_set>

namespace hulk::eor::dataset {
namespace {
char FoldAscii(char value) noexcept {
  return value>='A'&&value<='Z' ? static_cast<char>(value-'A'+'a') : value;
}
bool EqualAsciiInsensitive(std::string_view a,std::string_view b) noexcept {
  if(a.size()!=b.size())return false;
  for(std::size_t i=0;i<a.size();++i)
    if(FoldAscii(a[i])!=FoldAscii(b[i]))return false;
  return true;
}
const std::pair<const std::string,std::vector<Resource>>* FindUniqueGroup(
    std::string_view name,
    const std::map<std::string,std::vector<Resource>>& groups) {
  if(name.empty())throw std::invalid_argument("Dataset reference owner name is empty");
  const std::pair<const std::string,std::vector<Resource>>* found=nullptr;
  for(const auto& item:groups) {
    if(!EqualAsciiInsensitive(name,item.first))continue;
    if(found)throw std::invalid_argument(
        "Authenticated INDEX contains ambiguous case-insensitive Dataset owner groups");
    found=&item;
  }
  if(!found)throw std::out_of_range(
      "Dataset reference owner does not match an authenticated INDEX group");
  return found;
}
void ValidateIndexedGroup(const std::vector<Resource>& resources) {
  if(resources.empty())
    throw std::invalid_argument("Dataset reference owner resolves to an empty INDEX group");
  if(!std::is_sorted(resources.begin(),resources.end(),
      [](const Resource& a,const Resource& b){return a.hash<b.hash;}))
    throw std::invalid_argument("Authenticated INDEX group is not sorted by resource hash");
  for(std::size_t i=0;i<resources.size();++i) {
    if(!resources[i].hash || resources[i].reserved ||
       (i&&resources[i-1].hash==resources[i].hash))
      throw std::invalid_argument("Authenticated INDEX group has invalid or duplicate resource identity");
  }
}
}
ResolvedDatasetReferenceGraph ResolveDatasetReferenceGraph(
    const DatasetReferenceDocument& source,
    const std::map<std::string,std::vector<Resource>>& authenticated_groups) {
  if(source.resource_name.empty() || source.owners.empty() ||
     authenticated_groups.empty())
    throw std::invalid_argument("Dataset reference graph is missing its source or INDEX domain");
  ResolvedDatasetReferenceGraph result;
  result.source_resource_name=source.resource_name;
  result.owners.reserve(source.owners.size());
  std::size_t actual_total=0;
  for(const auto& owner:source.owners) {
    const auto* group=FindUniqueGroup(owner.owner_name,authenticated_groups);
    ValidateIndexedGroup(group->second);
    ResolvedDatasetOwnerReferences resolved;
    resolved.source_owner_name=owner.owner_name;
    resolved.indexed_group_name=group->first;
    resolved.references.reserve(owner.resource_ids.size());
    for(const auto hash:owner.resource_ids) {
      if(actual_total==std::numeric_limits<std::size_t>::max())
        throw std::length_error("Dataset reference graph count overflow");
      ++actual_total;
      ResolvedDatasetResourceReference item;
      item.resource_id=hash;
      if(hash) {
        const auto found=std::lower_bound(group->second.begin(),group->second.end(),hash,
            [](const Resource& resource,std::uint32_t id){return resource.hash<id;});
        if(found==group->second.end()||found->hash!=hash)
          throw std::out_of_range(
              "Non-null Dataset reference is absent from its authenticated INDEX group");
        item.indexed_resource=*found;
      }
      resolved.references.push_back(std::move(item));
    }
    result.owners.push_back(std::move(resolved));
  }
  if(actual_total!=source.total_references)
    throw std::invalid_argument("Dataset reference document count does not match its owner records");
  result.total_references=actual_total;
  return result;
}

std::vector<std::uint32_t> CollectResolvedDatasetGroupResourceHashes(
    const ResolvedDatasetReferenceGraph& graph,std::string_view indexed_group_name) {
  if(graph.source_resource_name.empty() || indexed_group_name.empty())
    throw std::invalid_argument("Dataset resource extraction requires a source and INDEX group");
  std::size_t observed=0;
  std::vector<std::uint32_t> result;
  std::unordered_set<std::uint32_t> seen;
  for(const auto& owner:graph.owners) {
    if(owner.source_owner_name.empty() || owner.indexed_group_name.empty())
      throw std::invalid_argument("Resolved Dataset graph contains an unnamed owner");
    if(observed>std::numeric_limits<std::size_t>::max()-owner.references.size())
      throw std::length_error("Resolved Dataset graph reference count overflow");
    observed+=owner.references.size();
    if(!EqualAsciiInsensitive(owner.indexed_group_name,indexed_group_name))continue;
    for(const auto& reference:owner.references) {
      if(!reference.resource_id) {
        if(reference.indexed_resource)
          throw std::invalid_argument("Null Dataset reference unexpectedly owns an INDEX record");
        continue;
      }
      if(!reference.indexed_resource ||
         reference.indexed_resource->hash!=reference.resource_id ||
         !reference.indexed_resource->size ||
         reference.indexed_resource->reserved)
        throw std::invalid_argument("Resolved Dataset reference lost its authenticated INDEX identity");
      if(seen.insert(reference.resource_id).second)
        result.push_back(reference.resource_id);
    }
  }
  if(observed!=graph.total_references)
    throw std::invalid_argument("Resolved Dataset graph count does not match owner references");
  return result;
}

} // namespace hulk::eor::dataset
