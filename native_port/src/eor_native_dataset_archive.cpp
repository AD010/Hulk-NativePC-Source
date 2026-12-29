#include "eor_native_dataset_archive.h"
#include "eor_original_archive_layout.h"

#include <stdexcept>
#include <system_error>
#include <string>
#include <utility>

namespace hulk::eor::dataset {

OriginalDatasetArchive OriginalDatasetArchive::OpenFromRoot(
    const std::filesystem::path& game_data_root) {
  if (game_data_root.empty())
    throw std::invalid_argument("Original USA DATASETS game-data root is empty");

  std::string last_error;
  for (const auto& location : source::OriginalArchiveLocations(game_data_root)) {
    const auto archive = location.directory / "DATASETS.ARC";
    if (!source::IsArchiveFile(archive))
      continue;
    try {
      return OpenPinnedUsa(location.index, archive);
    } catch (const std::exception& error) {
      last_error = error.what();
    }
  }
  if (!last_error.empty())
    throw std::runtime_error("No coherent pinned-USA INDEX.IND/DATASETS.ARC family: " + last_error);
  throw std::runtime_error("No DATASETS.ARC was found beside a candidate USA index");
}

OriginalDatasetArchive OriginalDatasetArchive::OpenFromArchiveDirectory(
    const std::filesystem::path& game_data_root,
    const std::filesystem::path& archive_directory) {
  if (game_data_root.empty() || archive_directory.empty())
    throw std::invalid_argument("Original USA DATASETS family paths must not be empty");

  std::error_code error;
  const auto selected_directory = std::filesystem::weakly_canonical(
      archive_directory, error);
  if (error || selected_directory.empty() ||
      !std::filesystem::is_directory(selected_directory, error) || error)
    throw std::invalid_argument("Selected original USA archive directory is not accessible");

  const auto archive = selected_directory / "DATASETS.ARC";
  if (!source::IsArchiveFile(archive))
    throw std::runtime_error("DATASETS.ARC is missing beside the selected original USA graphics archives");

  std::string last_error;
  for (const auto& location : source::OriginalArchiveLocations(game_data_root)) {
    const auto candidate_directory = std::filesystem::weakly_canonical(
        location.directory, error);
    if (error) {
      error.clear();
      continue;
    }
    if (candidate_directory != selected_directory)
      continue;
    try {
      // The archive path is fixed to the graphics family's directory. Search
      // only candidate index files paired with that same physical directory.
      return OpenPinnedUsa(location.index, archive);
    } catch (const std::exception& exception) {
      last_error = exception.what();
    }
  }
  if (!last_error.empty())
    throw std::runtime_error(
        "Selected graphics directory has no matching full-USA DATASETS index: " + last_error);
  throw std::runtime_error(
      "Selected graphics directory has no candidate full-USA INDEX.IND");
}

OriginalDatasetArchive OriginalDatasetArchive::OpenPinnedUsa(
    const std::filesystem::path& index_path,
    const std::filesystem::path& archive_path) {
  if (index_path.empty() || archive_path.empty())
    throw std::invalid_argument("Original USA DATASETS source paths must not be empty");

  std::error_code error;
  const auto resolved_archive = std::filesystem::weakly_canonical(archive_path, error);
  if (error || resolved_archive.empty() ||
      !std::filesystem::is_regular_file(resolved_archive, error) || error)
    throw std::invalid_argument("Original USA DATASETS.ARC is not an accessible regular file");

  const auto index = Index::LoadPinnedUsa(index_path);
  const auto group = index.groups().find("Datasets");
  if (group == index.groups().end() ||
      group->second.size() != kUsaDatasetResourceCount)
    throw std::runtime_error("Pinned USA index does not contain the exact 1,114-entry Datasets group");
  if (!ArchiveCoversIndexedGroup(group->second, resolved_archive))
    throw std::runtime_error("Original USA DATASETS.ARC does not cover every indexed Datasets extent");

  std::unordered_map<std::uint32_t, Resource> resources;
  resources.reserve(group->second.size());
  for (const auto& resource : group->second) {
    if (!resources.emplace(resource.hash, resource).second)
      throw std::runtime_error("Pinned USA Datasets group contains a duplicate resource ID");
  }
  if (resources.size() != kUsaDatasetResourceCount)
    throw std::runtime_error("Pinned USA Datasets resource identity census changed");

  return OriginalDatasetArchive(resolved_archive, std::move(resources), index.groups());
}

bool OriginalDatasetArchive::Contains(std::uint32_t resource_id) const noexcept {
  return resources_.contains(resource_id);
}

std::vector<std::byte> OriginalDatasetArchive::ReadPackedResource(
    std::uint32_t resource_id) const {
  const auto it = resources_.find(resource_id);
  if (it == resources_.end())
    throw std::out_of_range("Dataset resource ID is not present in the authenticated USA index");
  if (it->second.size > kMaximumResourceBytes)
    throw std::length_error("Indexed USA Dataset resource exceeds the native reader limit");
  return ReadResource(archive_path_, it->second, kMaximumResourceBytes);
}

DecodedDatasetResource OriginalDatasetArchive::ReadDecodedResource(
    std::uint32_t resource_id, const DatasetResourceLimits& limits) const {
  const auto packed = ReadPackedResource(resource_id);
  return DecodeIndexedDatasetResource(packed, resource_id, limits);
}

}  // namespace hulk::eor::dataset
