#include "eor_native_pc_game_session.h"
#include "eor_native_dataset_model_prefetch.h"

#include "DeviceContext.h"
#include "RenderDevice.h"
#include "RefCntAutoPtr.hpp"

#include <array>
#include <stdexcept>
#include <system_error>
#include <string>
#include <utility>
#include <unordered_set>

namespace hulk::eor::world {
namespace {
std::filesystem::path ResolveSourceFile(
    const std::filesystem::path& root,const char* canonical,const char* archived) {
  if(root.empty())throw std::invalid_argument("NativePC shader package root is empty");
  std::error_code ec;
  const auto preferred=root/canonical;
  if(std::filesystem::is_regular_file(preferred,ec)&&!ec)return preferred;
  ec.clear();
  const auto alternate=root/archived;
  if(std::filesystem::is_regular_file(alternate,ec)&&!ec)return alternate;
  throw std::runtime_error(
      std::string("NativePC original shader package is missing both ")+
      canonical+" and "+archived);
}
}

struct NativePcGameSession::State {
  Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device;
  Diligent::RefCntAutoPtr<Diligent::IDeviceContext> immediate_context;
  std::unique_ptr<NativeOriginalArcGameRuntime> archives;
  std::unique_ptr<NativePcAotShaderPackage> shaders;
  bool stopped=false;

  State(const std::filesystem::path& game_root,
        const std::filesystem::path& shader_root,
        Diligent::IRenderDevice* render_device,
        Diligent::IDeviceContext* render_context)
      :device(render_device),immediate_context(render_context) {
    if(!render_device ||
       render_device->GetDeviceInfo().Type!=Diligent::RENDER_DEVICE_TYPE_VULKAN ||
       !render_context)
      throw std::invalid_argument(
          "NativePC game session requires one live Vulkan device and immediate context");

    // Authenticate the complete retail USA archive family and create its
    // native model/texture/Havok readers on the render owner before admitting
    // any source model request.
    archives=std::make_unique<NativeOriginalArcGameRuntime>(
        game_root,device.RawPtr(),immediate_context.RawPtr());

    const auto bank=ResolveSourceFile(shader_root,
        "hulk_shader_bank.bin","HEORSPV1.bin");
    const auto effects=ResolveSourceFile(shader_root,
        "hulk_effect_ledger.bin","HEORMAT2.bin");
    const auto reflection=ResolveSourceFile(shader_root,
        "hulk_shader_reflection.bin","HEORREF1.bin");
    const auto samplers=ResolveSourceFile(shader_root,
        "hulk_sampler_bank.bin","HEORSMP1.bin");

    // Constructor cross-checks every source pair against all four complete
    // banks. Attach only after that succeeds, to this exact device generation.
    shaders=std::make_unique<NativePcAotShaderPackage>(
        bank,effects,reflection,samplers);
    shaders->AttachVulkanDevice(device.RawPtr());
  }

  void Shutdown() noexcept {
    if(stopped)return;
    stopped=true;
    // Original archive runtime waits for this same immediate context before
    // releasing uploaded model buffers and original texture SRVs.
    if(archives)archives->ShutdownAfterGpuCompletion();
    archives.reset();
    // Shader modules are released only after archive/device work is retired.
    if(shaders)shaders->ClearAfterGpuCompletion();
    shaders.reset();
    immediate_context.Release();
    device.Release();
  }
};

NativePcGameSession::NativePcGameSession(
    const std::filesystem::path& game_root,
    const std::filesystem::path& shader_root,
    Diligent::IRenderDevice* device,
    Diligent::IDeviceContext* immediate_context)
    :state_(std::make_unique<State>(game_root,shader_root,device,immediate_context)) {}

NativePcGameSession::~NativePcGameSession() noexcept {
  ShutdownAfterGpuCompletion();
}

bool NativePcGameSession::UsesOriginalArcSource() const noexcept {
  return state_&&!state_->stopped&&bool(state_->archives);
}
const std::filesystem::path& NativePcGameSession::GameDataRoot() const noexcept {
  static const std::filesystem::path empty;
  return UsesOriginalArcSource()?state_->archives->GameDataRoot():empty;
}
const source::GraphicsArchivePaths& NativePcGameSession::Archives() const noexcept {
  static const source::GraphicsArchivePaths empty;
  return UsesOriginalArcSource()?state_->archives->Archives():empty;
}
std::size_t NativePcGameSession::ModelCount() const noexcept {
  return UsesOriginalArcSource()?state_->archives->ModelCount():0u;
}
std::size_t NativePcGameSession::TextureCount() const noexcept {
  return UsesOriginalArcSource()?state_->archives->TextureCount():0u;
}
std::size_t NativePcGameSession::StreamTextureCount() const noexcept {
  return UsesOriginalArcSource()?state_->archives->StreamTextureCount():0u;
}
std::size_t NativePcGameSession::DatasetResourceCount() const noexcept {
  return UsesOriginalArcSource()?state_->archives->DatasetResourceCount():0u;
}
std::size_t NativePcGameSession::ShaderCount() const noexcept {
  return state_&&!state_->stopped&&state_->shaders?state_->shaders->ShaderCount():0u;
}
std::size_t NativePcGameSession::EffectCount() const noexcept {
  return state_&&!state_->stopped&&state_->shaders?state_->shaders->EffectCount():0u;
}

const hulk::eor::reflection::OriginalClassCatalog&
NativePcGameSession::OriginalClasses() const {
  return OriginalArchiveRuntime().OriginalClasses();
}

NativeOriginalArcGameRuntime& NativePcGameSession::OriginalArchiveRuntime() {
  if(!UsesOriginalArcSource())
    throw std::logic_error("NativePC original-ARC runtime is unavailable or shut down");
  return *state_->archives;
}
const NativeOriginalArcGameRuntime&
NativePcGameSession::OriginalArchiveRuntime() const {
  if(!UsesOriginalArcSource())
    throw std::logic_error("NativePC original-ARC runtime is unavailable or shut down");
  return *state_->archives;
}
NativePcAotShaderPackage& NativePcGameSession::AotPackage() {
  if(state_==nullptr||state_->stopped||!state_->shaders)
    throw std::logic_error("NativePC AOT package is unavailable or shut down");
  return *state_->shaders;
}
const NativePcAotShaderPackage& NativePcGameSession::AotPackage() const {
  if(state_==nullptr||state_->stopped||!state_->shaders)
    throw std::logic_error("NativePC AOT package is unavailable or shut down");
  return *state_->shaders;
}
const aot::EffectCatalog& NativePcGameSession::Effects() const {
  return AotPackage().Effects();
}
const aot::ReflectionBank& NativePcGameSession::Reflection() const {
  return AotPackage().Reflection();
}
const aot::OriginalXdkShaderSamplers& NativePcGameSession::SamplerCatalog() const {
  return AotPackage().Samplers();
}
const std::map<std::string,std::vector<Resource>>&
NativePcGameSession::DatasetIndexedGroups() const {
  return OriginalArchiveRuntime().DatasetIndexedGroups();
}
dataset::ResolvedDatasetReferenceGraph
NativePcGameSession::ReadResolvedDatasetReferences(
    std::uint32_t hash,const dataset::DatasetResourceLimits& resource_limits,
    const dataset::DatasetReferenceLimits& reference_limits) const {
  const auto source=OriginalArchiveRuntime().ReadDatasetReferenceList(
      hash,resource_limits,reference_limits);
  return dataset::ResolveDatasetReferenceGraph(
      source,OriginalArchiveRuntime().DatasetIndexedGroups());
}

std::vector<std::uint32_t> NativePcGameSession::PrefetchResolvedModelReferences(
    const dataset::ResolvedDatasetReferenceGraph& graph,bool current_frame) {
  auto hashes=dataset::CollectResolvedDatasetGroupResourceHashes(graph,"Models");
  if(!hashes.empty())
    RequestWorldModels(std::span<const std::uint32_t>(hashes),current_frame);
  return hashes;
}

std::vector<std::uint32_t> NativePcGameSession::PrefetchDatasetModelReferences(
    std::uint32_t dataset_resource_hash,
    const dataset::DatasetResourceLimits& resource_limits,
    const dataset::DatasetReferenceLimits& reference_limits,bool current_frame) {
  const auto graph=ReadResolvedDatasetReferences(
      dataset_resource_hash,resource_limits,reference_limits);
  return PrefetchResolvedModelReferences(graph,current_frame);
}
std::vector<dataset::BruceBreakableQuickData>
NativePcGameSession::ReadBruceBreakableQuickDatas(
    std::uint32_t hash,const dataset::DatasetResourceLimits& resource_limits,
    const dataset::ParseLimits& parse_limits) const {
  return OriginalArchiveRuntime().ReadBruceBreakableQuickDatas(
      hash,resource_limits,parse_limits);
}

std::vector<NativeDatasetHavokImage>
NativePcGameSession::LoadBruceBreakableHavokImages(
    std::uint32_t hash,const dataset::DatasetResourceLimits& resource_limits,
    const dataset::ParseLimits& parse_limits,
    const havok::DatasetPackfileLimits& envelope_limits) const {
  return OriginalArchiveRuntime().LoadBruceBreakableHavokImages(
      hash,resource_limits,parse_limits,envelope_limits);
}

std::vector<std::uint32_t> NativePcGameSession::PrefetchBruceBreakableModelReferences(
    std::uint32_t dataset_resource_hash,
    const dataset::DatasetResourceLimits& resource_limits,
    const dataset::ParseLimits& parse_limits,bool current_frame) {
  const auto quickdatas=ReadBruceBreakableQuickDatas(
      dataset_resource_hash,resource_limits,parse_limits);
  auto hashes=dataset::CollectBruceBreakableModelResourceHashes(quickdatas);
  if(!hashes.empty())
    RequestWorldModels(std::span<const std::uint32_t>(hashes),current_frame);
  return hashes;
}

std::vector<std::uint32_t> NativePcGameSession::PrefetchKnownDatasetModelAssets(
    std::uint32_t dataset_resource_hash,
    const dataset::DatasetResourceLimits& resource_limits,
    const dataset::ParseLimits& parse_limits,
    const dataset::DatasetReferenceLimits& reference_limits,bool current_frame) {
  // Read the authenticated envelope once. The on-disk mode decides which
  // proven parser is legal: mode 2 is reference-only; modes 0/1 have named
  // groups; modes >=3 carry no admitted model references.
  auto decoded=OriginalArchiveRuntime().ReadDecodedDatasetResource(
      dataset_resource_hash,resource_limits);
  const auto& groups=OriginalArchiveRuntime().DatasetIndexedGroups();
  std::vector<std::uint32_t> hashes;
  if(decoded.mode==2u) {
    hashes=dataset::CollectMode2DatasetModelAssetHashes(
        decoded,groups,reference_limits);
  } else if(decoded.mode<2u) {
    auto document=dataset::OwnDatasetDocument(
        std::move(decoded),dataset::ByteOrder::BigEndian,parse_limits);
    dataset::ValidateDatasetDocumentAgainstIndexGroups(document,groups);
    const auto breakables=
        dataset::DecodeBruceBreakableQuickDataGroup(document,groups);
    hashes=dataset::CollectKnownDatasetModelAssetHashes(
        document,groups,breakables);
  }

  if(!hashes.empty())
    RequestWorldModels(std::span<const std::uint32_t>(hashes),current_frame);
  return hashes;
}

NativePcDatasetAssetBatch NativePcGameSession::LoadKnownDatasetAssetBatch(
    std::uint32_t dataset_resource_hash,
    const dataset::DatasetResourceLimits& resource_limits,
    const dataset::ParseLimits& parse_limits,
    const dataset::DatasetReferenceLimits& reference_limits,
    const havok::DatasetPackfileLimits& envelope_limits,bool current_frame) {
  // Decode one authenticated Dataset envelope and route only to the parser
  // admitted for its exact source mode. The returned batch is assembled before
  // any model request is queued, so malformed nested resources fail closed.
  if(!dataset_resource_hash)
    throw std::invalid_argument("NativePC Dataset asset batch requires a nonzero USA resource hash");
  auto decoded=OriginalArchiveRuntime().ReadDecodedDatasetResource(
      dataset_resource_hash,resource_limits);
  const auto& groups=OriginalArchiveRuntime().DatasetIndexedGroups();
  NativePcDatasetAssetBatch batch;
  batch.source_dataset_resource_hash=dataset_resource_hash;
  batch.source_dataset_mode=decoded.mode;
  if(decoded.mode==2u) {
    // USA mode 2 has only owner references, never named QuickData groups.
    batch.model_resource_hashes=
        dataset::CollectMode2DatasetModelAssetHashes(
            decoded,groups,reference_limits);
  } else if(decoded.mode<2u) {
    auto document=dataset::OwnDatasetDocument(
        std::move(decoded),dataset::ByteOrder::BigEndian,parse_limits);
    dataset::ValidateDatasetDocumentAgainstIndexGroups(document,groups);
    auto breakables=
        dataset::DecodeBruceBreakableQuickDataGroup(document,groups);
    batch.model_resource_hashes=
        dataset::CollectKnownDatasetModelAssetHashes(
            document,groups,breakables);
    const auto havok_references=
        dataset::CollectBruceBreakableHavokResourceReferences(breakables);
    auto havok_images=
        OriginalArchiveRuntime().LoadBruceBreakableHavokImagesFromReferences(
            document,havok_references,envelope_limits);
    if(havok_images.size()!=havok_references.size())
      throw std::logic_error(
          "Nested Havok image count differs from its typed USA resource references");
    batch.havok_assets.reserve(havok_references.size());
    for(std::size_t i=0;i<havok_references.size();++i) {
      batch.havok_assets.push_back({
          havok_references[i],std::move(havok_images[i])});
    }
    // Preserve the exact QuickData owner/stage metadata that produced these
    // references. The consumer can correlate each stage field with a typed
    // reference+image pair without rereading or re-decoding the archive.
    batch.breakable_quickdatas=std::move(breakables);
  }

  if(!batch.model_resource_hashes.empty())
    RequestWorldModels(
        std::span<const std::uint32_t>(batch.model_resource_hashes),current_frame);
  return batch;
}

void NativePcGameSession::RequestWorldModels(
    std::span<const std::uint32_t> hashes,bool current_frame) {
  if(!UsesOriginalArcSource())
    throw std::logic_error("NativePC original-ARC game session is shut down");
  state_->archives->RequestWorldModels(hashes,current_frame);
}
bool NativePcGameSession::TickSourceVerifiedModels() {
  if(!UsesOriginalArcSource())
    throw std::logic_error("NativePC original-ARC game session is shut down");
  return state_->archives->TickSourceVerifiedModels();
}
std::shared_ptr<const model::UploadedOriginalModel>
NativePcGameSession::ResidentModel(std::uint32_t hash) const {
  if(!UsesOriginalArcSource())return {};
  return state_->archives->ResidentModel(hash);
}
bool NativePcGameSession::FailedWorldModel(std::uint32_t hash) const {
  return UsesOriginalArcSource()&&state_->archives->Failed(hash);
}
void NativePcGameSession::RetryFailedWorldModel(std::uint32_t hash) {
  if(!UsesOriginalArcSource())
    throw std::logic_error("NativePC original-ARC game session is shut down");
  state_->archives->RetryFailed(hash);
}
textures::OriginalTextureBatch
NativePcGameSession::LoadSurfaceTextureCandidates(std::uint32_t hash) const {
  if(!UsesOriginalArcSource())
    throw std::logic_error("NativePC original-ARC game session is shut down");
  return state_->archives->LoadSurfaceTextureCandidates(hash);
}
std::shared_ptr<const gpu::UploadedEorTexture>
NativePcGameSession::AcquireTexture(
    std::uint32_t hash,gpu::OriginalTextureColorSpace color_space,
    gpu::OriginalTextureViewKind view) {
  if(!UsesOriginalArcSource()||!state_->archives)
    throw std::logic_error("NativePC original texture runtime is shut down");
  return state_->archives->AcquireTexture(hash,color_space,view);
}
Diligent::IShader* NativePcGameSession::AcquireShader(
    const aot::Digest& digest,aot::Stage stage) {
  if(state_==nullptr||state_->stopped||!state_->shaders)
    throw std::logic_error("NativePC original AOT shader package is shut down");
  return state_->shaders->GetOrCreate(digest,stage);
}
bool NativePcGameSession::HasEffectPassCandidate(
    std::uint32_t effect,std::uint32_t pass,
    const aot::Digest& vertex,const aot::Digest& pixel) const noexcept {
  return state_&&!state_->stopped&&state_->shaders&&
      state_->shaders->HasEffectPassCandidate(effect,pass,vertex,pixel);
}
const aot::ReflectedShader* NativePcGameSession::FindShaderReflection(
    const aot::Digest& digest,aot::Stage stage) const noexcept {
  return state_&&!state_->stopped&&state_->shaders?
      state_->shaders->FindOriginalReflection(digest,stage):nullptr;
}
const std::vector<aot::OriginalXdkShaderSampler>*
NativePcGameSession::FindSamplerDeclarations(
    const aot::Digest& digest,aot::Stage stage) const noexcept {
  return state_&&!state_->stopped&&state_->shaders?
      state_->shaders->FindOriginalXdkSamplerDeclarations(digest,stage):nullptr;
}
Diligent::IRenderDevice* NativePcGameSession::Device() const noexcept {
  return state_&&!state_->stopped?state_->device.RawPtr():nullptr;
}
Diligent::IDeviceContext* NativePcGameSession::ImmediateContext() const noexcept {
  return state_&&!state_->stopped?state_->immediate_context.RawPtr():nullptr;
}
void NativePcGameSession::ShutdownAfterGpuCompletion() noexcept {
  if(state_)state_->Shutdown();
}
} // namespace hulk::eor::world
