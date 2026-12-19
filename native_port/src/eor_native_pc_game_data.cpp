#include "eor_native_pc_game_data.h"
#include <stdexcept>
#include <utility>
namespace hulk::eor::world {
NativePcGameDataCatalog::NativePcGameDataCatalog(
    const std::filesystem::path& install_root)
    :root_(std::filesystem::weakly_canonical(install_root)),
     model_source_(std::make_unique<NativePcPackageModelSource>(root_/"models.hpk")),
     texture_package_(root_/"textures.hpk") {
  if(root_.empty() || !std::filesystem::is_directory(root_) ||
     !model_source_ || !model_source_->IndexedModelCount() ||
     !texture_package_.IndexedTextureCount())
    throw std::invalid_argument("NativePC installation has incomplete model/texture packages");
}
NativePcGameDataCatalog::~NativePcGameDataCatalog() noexcept=default;
size_t NativePcGameDataCatalog::ModelCount() const noexcept {
  return model_source_?model_source_->IndexedModelCount():0;
}
size_t NativePcGameDataCatalog::TextureCount() const noexcept {
  return texture_package_.IndexedTextureCount();
}
std::unique_ptr<NativeWorldStream> NativePcGameDataCatalog::CreateWorldStream(
    model::NativeMeshUploadBackend& backend,std::vector<LodTier> tiers,LodPolicy policy) {
  return std::make_unique<NativeWorldStream>(
      TakeModelSource(),backend,std::move(tiers),policy);
}
std::unique_ptr<ModelSource> NativePcGameDataCatalog::TakeModelSource() {
  if(!model_source_)
    throw std::logic_error("NativePC model package source has already been transferred");
  return std::move(model_source_);
}
void NativePcGameDataCatalog::InitializeTextureResidency(Diligent::IRenderDevice* device) {
  if(texture_residency_)
    throw std::logic_error("NativePC texture residency is already initialized");
  texture_residency_=std::make_unique<gpu::DiligentNativePcTextureResidency>(
      device,texture_package_);
}
std::shared_ptr<const gpu::NativePcUploadedTexture> NativePcGameDataCatalog::AcquireTexture(
    uint32_t hash,gpu::NativePcTextureColorSpace color_space,
    gpu::NativePcTextureViewKind view) {
  if(!texture_residency_)
    throw std::logic_error("NativePC texture residency requires Vulkan initialization");
  return texture_residency_->Acquire(hash,color_space,view);
}
void NativePcGameDataCatalog::ClearTextureResidency() noexcept {
  if(texture_residency_)texture_residency_->Clear();
}
} // namespace hulk::eor::world
