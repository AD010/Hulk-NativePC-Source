#include "eor_dataset_document.h"

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace hulk::eor::dataset {

namespace {
std::string FoldAsciiGroupName(std::string_view value) {
  if (value.empty())
    throw std::invalid_argument("Dataset document group name is empty");
  std::string folded;
  folded.reserve(value.size());
  for (const char raw : value) {
    const auto c = static_cast<unsigned char>(raw);
    if (c < 0x20u || c > 0x7eu)
      throw std::invalid_argument("Dataset document group name is not printable ASCII");
    folded.push_back(static_cast<char>(
        c >= static_cast<unsigned char>('A') &&
        c <= static_cast<unsigned char>('Z') ?
            c + static_cast<unsigned char>('a' - 'A') : c));
  }
  return folded;
}
}  // namespace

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

void ValidateDatasetDocumentAgainstIndexGroups(
    const OwnedDatasetDocument& document,
    const std::map<std::string, std::vector<::hulk::eor::Resource>>& index_groups) {
  // Dataset group identifiers are ASCII case-insensitive. The USA index
  // preserves authored capitalization (for example "WaveBanks"), while
  // DATASETS bodies may store the same identifier in lowercase ("wavebanks").
  std::map<std::string, const std::vector<::hulk::eor::Resource>*> folded_index;
  for (const auto& [name, records] : index_groups) {
    const auto folded = FoldAsciiGroupName(name);
    if (!folded_index.emplace(folded, &records).second)
      throw std::invalid_argument(
          "Authenticated USA index contains case-ambiguous group names");
  }

  for (const auto& group : document.groups) {
    const auto indexed_group = folded_index.find(FoldAsciiGroupName(group.name));
    if (indexed_group == folded_index.end())
      throw std::invalid_argument(
          "Dataset document group is absent from the authenticated USA index");
    const auto& indexed_records = *indexed_group->second;
    for (const auto& record : group.records) {
      const auto first = std::lower_bound(
          indexed_records.begin(), indexed_records.end(),
          record.resource_id,
          [](const ::hulk::eor::Resource& candidate, std::uint32_t hash) {
            return candidate.hash < hash;
          });
      if (first == indexed_records.end() ||
          first->hash != record.resource_id)
        throw std::invalid_argument(
            "Dataset document resource ID is absent from its authenticated USA group");
      const auto duplicate = std::next(first);
      if (duplicate != indexed_records.end() &&
          duplicate->hash == record.resource_id)
        throw std::invalid_argument(
            "Authenticated USA index has an ambiguous resource ID within a group");
      if (first->size != record.body_size)
        throw std::invalid_argument(
            "Dataset embedded body size differs from its authenticated USA index extent");
      (void)document.BodyBytes(record);
    }
  }
}

}  // namespace hulk::eor::dataset
