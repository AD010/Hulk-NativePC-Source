#pragma once
// NativePC asset catalog. Models may be streamed directly from a SHA-pinned
// USA INDEX.IND + range-validated MODELS.ARC, with models.hpk as a compatible
// fallback. DDS residency and original shader metadata remain host packages.
#include "eor_native_pc_package.h"
#include "eor_native_archive_source.h"
#include "eor_native_pc_texture_package.h"
#include "eor_diligent_pc_texture_residency.h"
#include "eor_native_pc_aot_shader_package.h"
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
  size_t SurfaceCount() const noexcept{return surface_count_;}
  size_t TextureReferenceCount() const noexcept{return texture_reference_count_;}
  size_t MissingTextureReferenceCount() const noexcept{return missing_texture_reference_count_;}
  bool ContainsTexture(uint32_t hash) const noexcept {
    return texture_source_ && texture_source_->Contains(hash);
  }
  // True when the original INDEX.IND/MODELS.ARC is the active source provider.
  // TEXTURES.ARC is not treated as a decoded host-GPU texture package here.
  bool UsesOriginalArchiveModelSource() const noexcept{return uses_original_archive_model_source_;}
  const std::filesystem::path& Root() const noexcept{return root_;}
  // Create a world stream backed by the converted PC model directory.
  // The source is transferred once; the backend must outlive the returned stream.
  std::unique_ptr<NativeWorldStream> CreateWorldStream(
      model::NativeMeshUploadBackend& backend,
      std::vector<LodTier> verified_native_tiers={},
      LodPolicy policy={});
  // Lower-level transfer for callers that own the stream lifecycle themselves.
  std::unique_ptr<ModelSource> TakeModelSource();
  // Initialize on the Vulkan render thread. The catalog owns the referenced
  // texture package and destroys the residency/cache before that package.
  void InitializeTextureResidency(Diligent::IRenderDevice* device);
  void InitializeAotShaderPackage(Diligent::IRenderDevice* device);
  [[nodiscard]] Diligent::IShader* AcquireAotShader(
      const aot::Digest& source,aot::Stage stage);
  [[nodiscard]] bool HasEffectPassCandidate(
      uint32_t effect_hash,uint32_t pass_index,
      const aot::Digest& vertex,const aot::Digest& pixel) const noexcept;
  [[nodiscard]] const aot::ReflectedShader* FindShaderReflection(
      const aot::Digest& source,aot::Stage stage) const noexcept;
  [[nodiscard]] const std::vector<aot::OriginalXdkShaderSampler>*
      FindXdkSamplerDeclarations(const aot::Digest& source,aot::Stage stage) const noexcept;
  void ClearAotShaderPackageAfterGpuCompletion() noexcept;
  std::shared_ptr<const gpu::NativePcUploadedTexture> AcquireTexture(
      uint32_t original_texture_hash,
      gpu::NativePcTextureColorSpace material_color_space,
      gpu::NativePcTextureViewKind shader_view_kind=gpu::NativePcTextureViewKind::Texture2D);
  void ClearTextureResidency() noexcept;
 private:
  std::filesystem::path root_;
  std::unique_ptr<ModelSource> model_source_;
  size_t model_count_=0;
  bool uses_original_archive_model_source_=false;
  std::unique_ptr<textures::NativePcTextureSource> texture_source_;
  std::unique_ptr<gpu::DiligentNativePcTextureResidency> texture_residency_;
  std::unique_ptr<NativePcAotShaderPackage> aot_shader_package_;
  size_t surface_count_=0;
  size_t texture_reference_count_=0;
  size_t missing_texture_reference_count_=0;
};
} // namespace hulk::eor::world
