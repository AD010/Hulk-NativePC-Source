#include "eor_native_archive_game_data.h"
#include "eor_original_texture_assets.h"
#include <stdexcept>
#include <utility>

namespace hulk::eor::world {

NativeOriginalArcGameDataCatalog::NativeOriginalArcGameDataCatalog(
    const std::filesystem::path& selected_game_root) {
  if(selected_game_root.empty())
    throw std::invalid_argument("Original EoR game-data root is empty");
  root_=std::filesystem::weakly_canonical(selected_game_root);
  if(root_.empty() || !std::filesystem::is_directory(root_))
    throw std::invalid_argument("Original EoR game-data root is not a directory");

  auto found=source::FindGraphicsArchives(root_);
  if(!found)
    throw std::runtime_error(
        "No coherent pinned-USA INDEX.IND/MODELS.ARC/TEXTURES.ARC family was found");
  if(found->streams.empty())
    throw std::runtime_error(
        "Original USA TEXSTREAMS.ARC is required; refusing a resident-only partial asset set");

  // Re-open the exact selected index with the strict graphics authenticator.
  // It rejects retail-PC/other-region tables and checks the original census.
  const auto index=Index::LoadPinnedUsaGraphicsArchive(found->index);
  const auto models=index.groups().find("Models");
  const auto texture_group=index.groups().find("Textures");
  const auto streams=index.groups().find("TexStreams");
  if(models==index.groups().end() || models->second.size()!=4174u ||
     texture_group==index.groups().end() || texture_group->second.size()!=6669u ||
     streams==index.groups().end() || streams->second.size()!=5836u ||
     !ArchiveCoversIndexedGroup(models->second,found->models) ||
     !ArchiveCoversIndexedGroup(texture_group->second,found->textures) ||
     !ArchiveCoversIndexedGroup(streams->second,found->streams))
    throw std::runtime_error(
        "Original USA IND/ARC family failed complete model/texture/stream coverage");

  archives_=std::move(*found);
  model_source_=std::make_unique<ArchiveModelSource>(
      archives_.index,archives_.models);
  texture_assets_=std::make_unique<textures::OriginalXboxTextureAssets>(
      textures::OriginalXboxTextureAssets::OpenPinnedUsa(
          archives_.index,archives_.textures,archives_.streams));
}

NativeOriginalArcGameDataCatalog::~NativeOriginalArcGameDataCatalog() noexcept=default;

std::unique_ptr<ModelSource> NativeOriginalArcGameDataCatalog::TakeModelSource() {
  if(!model_source_)
    throw std::logic_error("Original ARC model source has already been transferred");
  return std::move(model_source_);
}

void NativeOriginalArcGameDataCatalog::InitializeTextureResidency(
    Diligent::IRenderDevice* device) {
  if(texture_residency_)
    throw std::logic_error("Original ARC Vulkan texture residency is already initialized");
  if(!texture_assets_)
    throw std::logic_error("Original ARC texture assets are unavailable");
  texture_residency_=std::make_unique<gpu::DiligentOriginalTextureResidency>(
      device,*texture_assets_);
}

gpu::DiligentOriginalTextureResidency&
NativeOriginalArcGameDataCatalog::TextureResidency() {
  if(!texture_residency_)
    throw std::logic_error("Original ARC texture residency requires Vulkan initialization");
  return *texture_residency_;
}

void NativeOriginalArcGameDataCatalog::ClearTextureResidency() noexcept {
  if(texture_residency_)texture_residency_->Clear();
}

std::unique_ptr<NativeWorldStream>
NativeOriginalArcGameDataCatalog::CreateWorldStream(
    model::NativeMeshUploadBackend& backend,
    std::vector<LodTier> tiers,LodPolicy policy) {
  return std::make_unique<NativeWorldStream>(
      TakeModelSource(),backend,std::move(tiers),policy);
}

} // namespace hulk::eor::world
