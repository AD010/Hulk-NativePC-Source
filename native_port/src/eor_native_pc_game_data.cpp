#include "eor_native_pc_game_data.h"
#include <cstdio>
#include <utility>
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

  // The HPK surface directory stores authenticated source texture-reference
  // candidates used for material prefetch. They are not proof that a live
  // shader/pass binds every candidate. Count missing candidates for diagnostics
  // without rejecting the installation; a texture actually requested by a
  // verified Draw still fails closed in DiligentNativePcTextureResidency.
  const auto references=model_source_->ReadSurfaceTextureReferences();
  surface_count_=references.size();
  for(const auto& reference:references) {
    if(!reference.texture_hash)continue;
    ++texture_reference_count_;
    if(!texture_package_.Contains(reference.texture_hash))
      ++missing_texture_reference_count_;
  }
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
void NativePcGameDataCatalog::InitializeAotShaderPackage(Diligent::IRenderDevice* device) {
  if(aot_shader_package_)
    throw std::logic_error("NativePC AOT shader package is already initialized");
  auto package=std::make_unique<NativePcAotShaderPackage>(
      root_/"hulk_shader_bank.bin",root_/"HEORMAT2.bin",
      root_/"HEORREF1.bin",root_/"HEORSMP1.bin");
  package->AttachVulkanDevice(device);
  aot_shader_package_=std::move(package);
}
Diligent::IShader* NativePcGameDataCatalog::AcquireAotShader(
    const aot::Digest& source,aot::Stage stage) {
  if(!aot_shader_package_)
    throw std::logic_error("NativePC AOT shader package requires Vulkan initialization");
  return aot_shader_package_->GetOrCreate(source,stage);
}
bool NativePcGameDataCatalog::HasEffectPassCandidate(
    uint32_t effect,uint32_t pass,const aot::Digest& vertex,const aot::Digest& pixel) const noexcept {
  return aot_shader_package_ &&
      aot_shader_package_->HasEffectPassCandidate(effect,pass,vertex,pixel);
}
const aot::ReflectedShader* NativePcGameDataCatalog::FindShaderReflection(
    const aot::Digest& source,aot::Stage stage) const noexcept {
  return aot_shader_package_ ? aot_shader_package_->FindOriginalReflection(source,stage) : nullptr;
}
const std::vector<aot::OriginalXdkShaderSampler>*
NativePcGameDataCatalog::FindXdkSamplerDeclarations(
    const aot::Digest& source,aot::Stage stage) const noexcept {
  return aot_shader_package_ ? aot_shader_package_->FindOriginalXdkSamplerDeclarations(source,stage) : nullptr;
}
void NativePcGameDataCatalog::ClearAotShaderPackageAfterGpuCompletion() noexcept {
  if(aot_shader_package_) {
    aot_shader_package_->ClearAfterGpuCompletion();
    aot_shader_package_.reset();
  }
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
