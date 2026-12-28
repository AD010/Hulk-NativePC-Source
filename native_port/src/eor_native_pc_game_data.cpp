#include "eor_native_pc_game_data.h"
#include <cstdio>
#include <utility>
#include <stdexcept>
#include <utility>
namespace {
class ArchiveFirstModelSource final : public hulk::eor::world::ModelSource {
 public:
  ArchiveFirstModelSource(
      std::unique_ptr<hulk::eor::world::ArchiveModelSource> archive,
      std::unique_ptr<hulk::eor::world::NativePcPackageModelSource> fallback)
      :archive_(std::move(archive)),fallback_(std::move(fallback)) {
    if(!archive_)
      throw std::invalid_argument("Missing original archive model source");
  }
  std::optional<hulk::eor::model::LoadedNativeGeometry> Load(
      uint32_t hash) override {
    // Prefer a fully decoded original MODELS.ARC mesh. Some source records
    // still use an unclosed geometry layout; do not publish a zero-mesh model.
    try {
      auto original=archive_->Load(hash);
      if(original && !original->decoded_meshes.empty())return original;
    } catch(...) {
      // A separate CRC-validated HPK generation can still provide this ID.
    }
    if(fallback_)return fallback_->Load(hash);
    return std::nullopt;
  }
 private:
  std::unique_ptr<hulk::eor::world::ArchiveModelSource> archive_;
  std::unique_ptr<hulk::eor::world::NativePcPackageModelSource> fallback_;
};
} // namespace
namespace hulk::eor::world {
NativePcGameDataCatalog::NativePcGameDataCatalog(
    const std::filesystem::path& install_root)
    :root_(std::filesystem::weakly_canonical(install_root)),
     texture_source_(textures::OpenNativePcTextureSource(root_)) {
  if(root_.empty() || !std::filesystem::is_directory(root_))
    throw std::invalid_argument("NativePC installation root is unavailable");

  // Prefer the real USA source INDEX.IND/MODELS.ARC pair whenever present.
  // FindGraphicsArchives accepts only the two SHA-pinned USA index variants
  // and validates every Models/Textures/TexStreams range against its sibling ARC.
  if(const auto archives=source::FindGraphicsArchives(root_)) {
    auto original=std::make_unique<ArchiveModelSource>(
        archives->index,archives->models);
    model_count_=original->IndexedModelCount();
    std::unique_ptr<NativePcPackageModelSource> fallback;
    const auto package_path=root_/"models.hpk";
    if(std::filesystem::is_regular_file(package_path)) {
      fallback=std::make_unique<NativePcPackageModelSource>(package_path);
      // Prefetch diagnostics are sourced from an existing package's compact
      // material index; the original archive is not scanned eagerly.
      const auto references=fallback->ReadSurfaceTextureReferences();
      surface_count_=references.size();
      for(const auto& reference:references) {
        if(!reference.texture_hash)continue;
        ++texture_reference_count_;
        if(!texture_source_->Contains(reference.texture_hash))
          ++missing_texture_reference_count_;
      }
    }
    model_source_=std::make_unique<ArchiveFirstModelSource>(
        std::move(original),std::move(fallback));
    uses_original_archive_model_source_=true;
  } else {
    auto package=std::make_unique<NativePcPackageModelSource>(root_/"models.hpk");
    model_count_=package->IndexedModelCount();

    // HPK surface candidates are authenticated resource hints, not proof that
    // every candidate is bound by a live shader/pass. Actual Draw residency
    // still checks the exact texture, material and shader contract.
    const auto references=package->ReadSurfaceTextureReferences();
    surface_count_=references.size();
    for(const auto& reference:references) {
      if(!reference.texture_hash)continue;
      ++texture_reference_count_;
      if(!texture_source_->Contains(reference.texture_hash))
        ++missing_texture_reference_count_;
    }
    model_source_=std::move(package);
  }

  if(!model_source_ || !model_count_ || !texture_source_->IndexedTextureCount())
    throw std::invalid_argument(
        "NativePC requires a validated original model source and textures.hpk");
}
NativePcGameDataCatalog::~NativePcGameDataCatalog() noexcept=default;
size_t NativePcGameDataCatalog::ModelCount() const noexcept {
  return model_count_;
}
size_t NativePcGameDataCatalog::TextureCount() const noexcept {
  return texture_source_->IndexedTextureCount();
}
std::unique_ptr<NativeWorldStream> NativePcGameDataCatalog::CreateWorldStream(
    model::NativeMeshUploadBackend& backend,std::vector<LodTier> tiers,LodPolicy policy) {
  return std::make_unique<NativeWorldStream>(
      TakeModelSource(),backend,std::move(tiers),policy);
}
std::unique_ptr<ModelSource> NativePcGameDataCatalog::TakeModelSource() {
  if(!model_source_)
    throw std::logic_error("NativePC model source has already been transferred");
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
      device,*texture_source_);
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
