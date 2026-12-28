#include "eor_native_pc_game_data.h"

#include <stdexcept>
#include <utility>

namespace hulk::eor::world {
namespace {
std::filesystem::path ResolveNativePcAotFile(
    const std::filesystem::path& root,const char* filename) {
  const auto direct=root/filename;
  std::error_code error;
  if(std::filesystem::is_regular_file(direct,error) && !error)return direct;
  error.clear();
  const auto offline=root/"eor_offline"/filename;
  if(std::filesystem::is_regular_file(offline,error) && !error)return offline;
  // Preserve the direct path in the eventual diagnostic when neither
  // installation layout contains the required authenticated source bank.
  return direct;
}
} // namespace

NativePcGameDataCatalog::NativePcGameDataCatalog(
    const std::filesystem::path& install_root)
    :root_(std::filesystem::weakly_canonical(install_root)),
     texture_source_(textures::OpenNativePcTextureSource(root_)) {
  if(root_.empty() || !std::filesystem::is_directory(root_))
    throw std::invalid_argument("NativePC installation root is unavailable");

  // The production catalog consumes only the converted NativePC packages.
  // INDEX.IND, MODELS.ARC, TEXTURES.ARC and TEXSTREA.ARC are offline source
  // material; runtime package selection must not change when they are present.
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

  if(!model_source_ || !model_count_ || !texture_source_->IndexedTextureCount())
    throw std::invalid_argument(
        "NativePC requires validated models.hpk and textures.hpk packages");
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
  // Support both portable installation layouts: AOT files beside the
  // HPK packages, or grouped under eor_offline/. Each file is still parsed
  // and cross-validated by NativePcAotShaderPackage before device attach.
  auto package=std::make_unique<NativePcAotShaderPackage>(
      ResolveNativePcAotFile(root_,"hulk_shader_bank.bin"),
      ResolveNativePcAotFile(root_,"HEORMAT2.bin"),
      ResolveNativePcAotFile(root_,"HEORREF1.bin"),
      ResolveNativePcAotFile(root_,"HEORSMP1.bin"));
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
