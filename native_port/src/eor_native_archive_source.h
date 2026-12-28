#pragma once
// Real user's original Xbox 360 IND/ARC resource source; no extracted
// proprietary game content is redistributed or embedded in the executable.
#include "eor_native_world_stream.h"
#include "eor_original_model_assets.h"
#include "eor_original_archive_layout.h"
#include <filesystem>
namespace hulk::eor::source {
std::optional<GraphicsArchivePaths> FindGraphicsArchives(
    const std::filesystem::path& root);
std::optional<TextureArchivePaths> FindTextureArchives(
    const std::filesystem::path& root);
}
namespace hulk::eor::world {
class ArchiveModelSource final : public ModelSource {
 public:
  ArchiveModelSource(const std::filesystem::path& original_index,
                     const std::filesystem::path& original_archive);
  // Index injection is only for byte-exact parser tests; production takes
  // the path overload above and therefore requires a pinned USA model index.
  ArchiveModelSource(Index original_index,
                     const std::filesystem::path& original_archive);
  std::optional<::hulk::eor::model::LoadedNativeGeometry> Load(uint32_t original_hash) override;
  size_t IndexedModelCount() const noexcept;
 private:
  ::hulk::eor::model::OriginalModelAssets assets_;
};
}
