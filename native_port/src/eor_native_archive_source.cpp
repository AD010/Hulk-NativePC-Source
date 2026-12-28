#include "eor_native_archive_source.h"
#include <utility>
namespace hulk::eor::source {
std::optional<GraphicsArchivePaths> FindGraphicsArchives(
    const std::filesystem::path& root) {
  return FindGraphicsArchivesWithIndex(root,Index::LoadPinnedUsaGraphicsArchive);
}

std::optional<TextureArchivePaths> FindTextureArchives(
    const std::filesystem::path& root) {
  return FindTextureArchivesWithIndex(root,Index::LoadPinnedUsaGraphicsArchive);
}
} // namespace hulk::eor::source
namespace hulk::eor::world {
ArchiveModelSource::ArchiveModelSource(const std::filesystem::path& index,
  const std::filesystem::path& archive)
  :ArchiveModelSource(Index::LoadPinnedUsaModelArchive(index),archive) {}
ArchiveModelSource::ArchiveModelSource(Index index,
  const std::filesystem::path& archive)
  :assets_(::hulk::eor::model::OriginalModelAssets::Open(
      std::move(index),archive)) {}
std::optional<::hulk::eor::model::LoadedNativeGeometry>
ArchiveModelSource::Load(uint32_t hash) {
  return assets_.LoadNativeGeometryHash(hash);
}
size_t ArchiveModelSource::IndexedModelCount() const noexcept {
  return assets_.IndexedModelCount();
}
} // namespace hulk::eor::world
