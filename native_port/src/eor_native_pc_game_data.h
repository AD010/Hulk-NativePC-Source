#pragma once
// Installed NativePC asset catalog. The runtime opens only the converted
// models.hpk/textures.hpk host packages; no IND/ARC/XEX asset provider exists.
#include "eor_native_pc_package.h"
#include "eor_native_pc_texture_package.h"
#include "eor_diligent_pc_texture_residency.h"
#include <filesystem>
#include <memory>
#include <vector>
namespace hulk::eor::world {
class NativePcGameDataCatalog final {
 public:
  explicit NativePcGameDataCatalog(const std::filesystem::path& install_root);
  NativePcGameDataCatalog(const NativePcGameDataCatalog&)=delete;
  NativePcGameDataCatalog& operator=(const NativePcGameDataCatalog&)=delete;
  ~NativePcGameDataCatalog() noexcept;
  size_t ModelCount() const noexcept;
  size_t TextureCount() const noexcept;
  const std::filesystem::path& Root() const noexcept{return root_;}
  // Transfer the package-backed source into the asynchronous world stream.
  // It may be consumed exactly once; it never reopens an original archive.
  std::unique_ptr<ModelSource> TakeModelSource();
  // Initialize on the Vulkan render thread. The catalog owns the referenced
  // texture package and destroys the residency/cache before that package.
  void InitializeTextureResidency(Diligent::IRenderDevice* device);
  std::shared_ptr<const gpu::UploadedEorTexture> AcquireTexture(
      uint32_t original_texture_hash,
      gpu::OriginalTextureColorSpace material_color_space,
      gpu::OriginalTextureViewKind shader_view_kind=gpu::OriginalTextureViewKind::Native2D);
  void ClearTextureResidency() noexcept;
 private:
  std::filesystem::path root_;
  std::unique_ptr<NativePcPackageModelSource> model_source_;
  textures::NativePcTexturePackage texture_package_;
  std::unique_ptr<gpu::DiligentNativePcTextureResidency> texture_residency_;
};
} // namespace hulk::eor::world
