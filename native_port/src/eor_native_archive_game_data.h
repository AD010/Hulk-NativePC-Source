#pragma once
// Canonical NativePC game-data provider for the original IND/ARC layout.
// This is a native Win64 file/format reader, not an Xbox runtime. The
// original archive bytes remain the installed asset format; decoding to
// host vertex buffers and Vulkan images occurs only after indexed reads.
#include "eor_native_archive_source.h"
#include "eor_diligent_original_texture_residency.h"
#include "eor_original_texture_assets.h"
#include <filesystem>
#include <memory>
#include <vector>

namespace hulk::eor::world {

class NativeOriginalArcGameDataCatalog final {
 public:
  // Accepts a game root or a direct Data/Assets directory. Resolution only
  // succeeds for one coherent, cryptographically pinned USA IND/ARC family.
  explicit NativeOriginalArcGameDataCatalog(
      const std::filesystem::path& selected_game_root);
  NativeOriginalArcGameDataCatalog(const NativeOriginalArcGameDataCatalog&)=delete;
  NativeOriginalArcGameDataCatalog& operator=(const NativeOriginalArcGameDataCatalog&)=delete;
  NativeOriginalArcGameDataCatalog(NativeOriginalArcGameDataCatalog&&)=delete;
  NativeOriginalArcGameDataCatalog& operator=(NativeOriginalArcGameDataCatalog&&)=delete;
  ~NativeOriginalArcGameDataCatalog() noexcept;

  const source::GraphicsArchivePaths& Archives() const noexcept {
    return archives_;
  }
  const std::filesystem::path& Root() const noexcept { return root_; }

  // Transfer the archive-backed model source once into the asynchronous
  // NativeWorldStream. It reads original MODELS.ARC records through INDEX.IND.
  std::unique_ptr<ModelSource> TakeModelSource();

  // Original TEXTURES.ARC and TEXSTREAMS.ARC remain authoritative. The
  // Vulkan residency decodes authenticated Xenos texture storage to host
  // images; it does not load textures.hpk or call XDK/Xenos GPU services.
  void InitializeTextureResidency(Diligent::IRenderDevice* device);
  gpu::DiligentOriginalTextureResidency& TextureResidency();
  void ClearTextureResidency() noexcept;

  std::unique_ptr<NativeWorldStream> CreateWorldStream(
      model::NativeMeshUploadBackend& backend,
      std::vector<LodTier> verified_native_tiers = {},
      LodPolicy policy = {});

 private:
  std::filesystem::path root_;
  source::GraphicsArchivePaths archives_{};
  std::unique_ptr<ModelSource> model_source_;
  std::unique_ptr<textures::OriginalXboxTextureAssets> texture_assets_;
  // Declared after texture_assets_: destroyed first so its reference remains valid.
  std::unique_ptr<gpu::DiligentOriginalTextureResidency> texture_residency_;
};

} // namespace hulk::eor::world
