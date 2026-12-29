#pragma once

// Read-only source for the USA DATASETS.ARC index family. This exposes exact
// indexed resource payload bytes and intentionally does not interpret their
// class-specific serialization or the nested compressed-stream format.
#include "eor_archive.h"
#include "eor_dataset_deflate.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace hulk::eor::dataset {

class OriginalDatasetArchive final {
 public:
  static constexpr std::size_t kUsaDatasetResourceCount = 1114u;
  static constexpr std::size_t kMaximumResourceBytes = 256u * 1024u * 1024u;

  // Requires the exact SHA-pinned USA global IND, the 1,114-entry Datasets
  // group, and a DATASETS.ARC that covers every indexed extent.
  [[nodiscard]] static OriginalDatasetArchive OpenPinnedUsa(
      const std::filesystem::path& index_path,
      const std::filesystem::path& archive_path);
  // Selects an exact-USA index and DATASETS.ARC from one archive directory;
  // it never borrows an ARC from a neighboring candidate directory.
  [[nodiscard]] static OriginalDatasetArchive OpenFromRoot(
      const std::filesystem::path& game_data_root);
  // Resolve a full-USA index only inside the exact directory that supplied
  // the selected MODELS/TEXTURES/TEXSTREAMS family; never cross archive roots.
  [[nodiscard]] static OriginalDatasetArchive OpenFromArchiveDirectory(
      const std::filesystem::path& game_data_root,
      const std::filesystem::path& archive_directory);

  OriginalDatasetArchive(const OriginalDatasetArchive&) = delete;
  OriginalDatasetArchive& operator=(const OriginalDatasetArchive&) = delete;
  OriginalDatasetArchive(OriginalDatasetArchive&&) noexcept = default;
  OriginalDatasetArchive& operator=(OriginalDatasetArchive&&) noexcept = default;

  [[nodiscard]] std::size_t ResourceCount() const noexcept { return resources_.size(); }
  [[nodiscard]] bool Contains(std::uint32_t resource_id) const noexcept;
  [[nodiscard]] const std::filesystem::path& ArchivePath() const noexcept {
    return archive_path_;
  }
  [[nodiscard]] const std::map<std::string, std::vector<Resource>>&
  IndexedGroups() const noexcept { return indexed_groups_; }

  // Returns the exact indexed bytes. A compressed Dataset envelope remains
  // compressed; callers must use a verified decoder before parsing its body.
  [[nodiscard]] std::vector<std::byte> ReadPackedResource(
      std::uint32_t resource_id) const;
  // Bounded native decoding of the original envelope and its raw/ZIP blocks.
  // Named-group framing can then be checked with ParseDatasetGroups(); bodies
  // intentionally remain opaque until each class schema is proven.
  [[nodiscard]] DecodedDatasetResource ReadDecodedResource(
      std::uint32_t resource_id,
      const DatasetResourceLimits& limits = {}) const;

 private:
  OriginalDatasetArchive(std::filesystem::path archive_path,
      std::unordered_map<std::uint32_t, Resource> resources,
      std::map<std::string, std::vector<Resource>> indexed_groups)
      : archive_path_(std::move(archive_path)), resources_(std::move(resources)),
        indexed_groups_(std::move(indexed_groups)) {}

  std::filesystem::path archive_path_;
  std::unordered_map<std::uint32_t, Resource> resources_;
  std::map<std::string, std::vector<Resource>> indexed_groups_;
};

}  // namespace hulk::eor::dataset
