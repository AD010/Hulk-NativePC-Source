#include "eor_native_pc_game_runtime.h"

#include "eor_diligent_mesh_buffers.h"
#include "RenderDevice.h"
#include "RefCntAutoPtr.hpp"

#include <stdexcept>
#include <utility>

namespace hulk::eor::world {

struct NativePcGameRuntime::State {
  Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device;
  NativePcGameDataCatalog catalog;
  gpu::DiligentMeshUploadBackend mesh_upload;
  std::unique_ptr<NativeWorldStream> world_stream;
  bool stopped=false;

  State(const std::filesystem::path& root,Diligent::IRenderDevice* vulkan_device,
        std::vector<LodTier> tiers,LodPolicy policy)
      :device(vulkan_device),catalog(root),mesh_upload(vulkan_device) {
    if(!device || device->GetDeviceInfo().Type!=Diligent::RENDER_DEVICE_TYPE_VULKAN)
      throw std::invalid_argument("NativePC game runtime requires a live Vulkan device");

    // Authenticate the complete source-paired shader bank before exposing a
    // renderable runtime. Initialize both immutable package-backed GPU stores
    // on the render thread, then start the isolated model I/O worker.
    catalog.InitializeAotShaderPackage(device.RawPtr());
    catalog.InitializeTextureResidency(device.RawPtr());
    world_stream=catalog.CreateWorldStream(
        mesh_upload,std::move(tiers),policy);
  }

  void Shutdown() noexcept {
    if(stopped)return;
    stopped=true;
    // The runtime owns every model vertex/index buffer, DDS SRV and AOT
    // shader module. Drain the device before releasing any of those owners.
    try {if(device)device->IdleGPU();} catch(...) {}
    world_stream.reset();
    catalog.ClearTextureResidency();
    catalog.ClearAotShaderPackageAfterGpuCompletion();
  }
};

NativePcGameRuntime::NativePcGameRuntime(
    const std::filesystem::path& install_root,Diligent::IRenderDevice* vulkan_device,
    std::vector<LodTier> verified_lod_tiers,LodPolicy policy)
    :state_(std::make_unique<State>(install_root,vulkan_device,
                                   std::move(verified_lod_tiers),policy)) {}

NativePcGameRuntime::~NativePcGameRuntime() noexcept {
  ShutdownAfterGpuCompletion();
}

std::size_t NativePcGameRuntime::ModelCount() const noexcept {
  return state_?state_->catalog.ModelCount():0u;
}
std::size_t NativePcGameRuntime::TextureCount() const noexcept {
  return state_?state_->catalog.TextureCount():0u;
}
std::size_t NativePcGameRuntime::SurfaceCount() const noexcept {
  return state_?state_->catalog.SurfaceCount():0u;
}
std::size_t NativePcGameRuntime::TextureReferenceCount() const noexcept {
  return state_?state_->catalog.TextureReferenceCount():0u;
}
std::size_t NativePcGameRuntime::MissingTextureReferenceCount() const noexcept {
  return state_?state_->catalog.MissingTextureReferenceCount():0u;
}

void NativePcGameRuntime::RequestWorldModels(
    std::span<const std::uint32_t> hashes,bool current_draw) {
  if(!state_ || state_->stopped || !state_->world_stream)
    throw std::logic_error("NativePC game runtime is shut down");
  state_->world_stream->RequestSourceVerifiedModels(hashes,current_draw);
}

LodDecision NativePcGameRuntime::Tick(double distance) {
  if(!state_ || state_->stopped || !state_->world_stream)
    throw std::logic_error("NativePC game runtime is shut down");
  return state_->world_stream->Tick(distance);
}

bool NativePcGameRuntime::TickSourceVerifiedModels() {
  if(!state_ || state_->stopped || !state_->world_stream)
    throw std::logic_error("NativePC game runtime is shut down");
  return state_->world_stream->TickSourceVerifiedModels();
}

NativeWorldStream& NativePcGameRuntime::WorldStream() {
  if(!state_ || state_->stopped || !state_->world_stream)
    throw std::logic_error("NativePC game runtime is shut down");
  return *state_->world_stream;
}

gpu::DiligentMeshUploadBackend& NativePcGameRuntime::MeshUploadBackend() {
  if(!state_ || state_->stopped)
    throw std::logic_error("NativePC game runtime is shut down");
  return state_->mesh_upload;
}

Diligent::IRenderDevice* NativePcGameRuntime::Device() const noexcept {
  return state_ && !state_->stopped?state_->device.RawPtr():nullptr;
}

std::shared_ptr<const gpu::NativePcUploadedTexture>
NativePcGameRuntime::AcquireTexture(std::uint32_t hash,
    gpu::NativePcTextureColorSpace color_space,gpu::NativePcTextureViewKind view) {
  if(!state_ || state_->stopped)
    throw std::logic_error("NativePC game runtime is shut down");
  return state_->catalog.AcquireTexture(hash,color_space,view);
}

Diligent::IShader* NativePcGameRuntime::AcquireAotShader(
    const aot::Digest& digest,aot::Stage stage) {
  if(!state_ || state_->stopped)
    throw std::logic_error("NativePC game runtime is shut down");
  return state_->catalog.AcquireAotShader(digest,stage);
}

bool NativePcGameRuntime::HasEffectPassCandidate(
    std::uint32_t effect,std::uint32_t pass,
    const aot::Digest& vertex,const aot::Digest& pixel) const noexcept {
  return state_ && !state_->stopped &&
      state_->catalog.HasEffectPassCandidate(effect,pass,vertex,pixel);
}

const aot::ReflectedShader* NativePcGameRuntime::FindShaderReflection(
    const aot::Digest& digest,aot::Stage stage) const noexcept {
  return state_ && !state_->stopped
      ?state_->catalog.FindShaderReflection(digest,stage):nullptr;
}

const std::vector<aot::OriginalXdkShaderSampler>*
NativePcGameRuntime::FindXdkSamplerDeclarations(
    const aot::Digest& digest,aot::Stage stage) const noexcept {
  return state_ && !state_->stopped
      ?state_->catalog.FindXdkSamplerDeclarations(digest,stage):nullptr;
}

void NativePcGameRuntime::ShutdownAfterGpuCompletion() noexcept {
  if(state_)state_->Shutdown();
}

} // namespace hulk::eor::world
