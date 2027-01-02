#include "eor_native_pc_original_arc_game_runtime.h"

#include "RenderDevice.h"
#include "DeviceContext.h"
#include "RefCntAutoPtr.hpp"
#include "eor_diligent_mesh_buffers.h"
#include "eor_native_world_stream.h"
#include "eor_native_dataset_archive.h"
#include "eor_native_original_class_catalog_data.inc"

#include <algorithm>
#include <atomic>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <utility>
#include <unordered_set>
#include <vector>

namespace hulk::eor::world {
namespace {
// Generated from the authenticated USA XEX guest-RVA registrar at 0x826C35C0.
// The runtime catalog owns these source identities; PPC callback values remain
// opaque tokens and are never invoked by the native archive reader.
constexpr hulk::eor::reflection::OriginalClassSourceRecord
    kOriginalUsaClassRegistrations[] = {
#include "eor_native_original_class_catalog_data.inc"
};
static_assert(
    sizeof(kOriginalUsaClassRegistrations) /
        sizeof(kOriginalUsaClassRegistrations[0]) == 715u,
    "Authenticated USA class catalog census changed");
} // namespace

bool IsIndexedOriginalModelHash(
    std::span<const Resource> indexed_models,std::uint32_t hash) noexcept {
  if(!hash)return false;
  for(const auto& resource:indexed_models)
    if(resource.hash==hash)return true;
  return false;
}

struct NativeOriginalArcGameRuntime::State {
  // A frame/fence owner may outlive the game-data runtime. Uploaded mesh
  // batches call a raw backend pointer from their destructor, so the aliasing
  // resident lease keeps that backend alive until the model has released all
  // of its logical buffer handles. Field order is deliberate: resident is
  // destroyed before backend (members destruct in reverse declaration order).
  struct ResidentModelLease {
    std::shared_ptr<gpu::DiligentMeshUploadBackend> backend;
    std::shared_ptr<const model::UploadedOriginalModel> resident;
  };

  Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device;
  Diligent::RefCntAutoPtr<Diligent::IDeviceContext> immediate_context;
  std::filesystem::path root;
  source::GraphicsArchivePaths archives{};
  std::unique_ptr<textures::OriginalXboxTextureAssets> texture_assets;
  std::unique_ptr<dataset::OriginalDatasetArchive> dataset_archive;
  source::IndexedArchiveInventory archive_inventory;
  hulk::eor::reflection::OriginalClassCatalog original_classes;
  std::unique_ptr<havok::NativeHavokStore> havok_store;
  // Mirrors the USA cylinder-finish static across all Dataset resources.
  // The load API is const but may be called by parallel resource readers.
  std::mutex havok_finish_mutex;
  havok::NativeHavokCylinderFinishState havok_cylinder_finish_state;
  std::shared_ptr<gpu::DiligentMeshUploadBackend> mesh_upload;
  std::unique_ptr<gpu::DiligentOriginalArchiveTextureResidency> texture_residency;
  std::unique_ptr<NativeWorldStream> world_stream;
  std::size_t model_count=0;
  std::size_t texture_count=0;
  std::size_t stream_texture_count=0;
  std::unordered_set<std::uint32_t> indexed_model_hashes;
  std::atomic<bool> stopped{false};

  State(const std::filesystem::path& selected_root,
        Diligent::IRenderDevice* vulkan_device,
        Diligent::IDeviceContext* render_context)
      : original_classes(std::span<const hulk::eor::reflection::OriginalClassSourceRecord>(
            kOriginalUsaClassRegistrations)) {
    if(selected_root.empty())
      throw std::invalid_argument("Original USA game-data root is empty");

    std::error_code error;
    root=std::filesystem::weakly_canonical(selected_root,error);
    if(error || root.empty() || !std::filesystem::is_directory(root))
      throw std::invalid_argument(
          "Original USA game-data root is not an accessible directory");

    const auto found=source::FindGraphicsArchives(root);
    if(!found || found->streams.empty())
      throw std::runtime_error(
          "No complete original USA INDEX.IND/MODELS.ARC/TEXTURES.ARC/TEXSTREAMS.ARC family was found");

    // Authenticate the index identity, the exact resource census and every
    // indexed byte range before creating Vulkan resources or starting the
    // asynchronous model worker.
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

    // Dataset resources are part of the same canonical USA game-data family.
    // Resolve their own full-USA index and ARC together; do not reuse a
    // graphics-only alternate index or borrow an ARC from another directory.
    dataset_archive=std::make_unique<dataset::OriginalDatasetArchive>(
        dataset::OriginalDatasetArchive::OpenFromArchiveDirectory(
            root,found->models.parent_path()));
    archive_inventory=source::ResolveIndexedArchiveInventory(
        found->models.parent_path(),dataset_archive->IndexedGroups());
    havok_store=std::make_unique<havok::NativeHavokStore>();

    // Retain the immutable, authenticated model-hash domain. Runtime scene
    // producers must not enqueue unindexed candidates into the I/O worker.
    indexed_model_hashes.reserve(models->second.size());
    for(const auto& resource:models->second)
      if(resource.hash)indexed_model_hashes.insert(resource.hash);

    if(!vulkan_device ||
       vulkan_device->GetDeviceInfo().Type!=Diligent::RENDER_DEVICE_TYPE_VULKAN ||
       !render_context)
      throw std::invalid_argument(
          "Original USA game runtime requires a native Vulkan device and immediate context");

    // The texture source is opened from the same authenticated archive family
    // as the model worker. It is not discovered from a second arbitrary root.
    auto assets=textures::OriginalXboxTextureAssets::OpenPinnedUsa(
        found->index,found->textures,found->streams);
    texture_count=assets.IndexedTextureCount();
    if(texture_count!=6669u)
      throw std::runtime_error("Original USA texture catalog changed after authentication");
    texture_assets=std::make_unique<textures::OriginalXboxTextureAssets>(
        std::move(assets));
    device=vulkan_device;
    immediate_context=render_context;
    archives=*found;
    mesh_upload=std::make_shared<gpu::DiligentMeshUploadBackend>(device.RawPtr());
    texture_residency=
        std::make_unique<gpu::DiligentOriginalArchiveTextureResidency>(
            device.RawPtr(),*texture_assets);
    auto model_source=std::make_unique<ArchiveModelSource>(
        archives.index,archives.models);
    model_count=model_source->IndexedModelCount();
    if(model_count!=4174u)
      throw std::runtime_error("Original USA model catalog changed after authentication");
    stream_texture_count=streams->second.size();
    world_stream=std::make_unique<NativeWorldStream>(
        std::move(model_source),*mesh_upload,std::vector<LodTier>{});
  }

  void Shutdown() noexcept {
    {
      // Dataset ingestion and teardown share this lock: the source cylinder
      // finish coefficient and NativeHavokStore must outlive every in-flight
      // LoadDatasetHavokImageFromDocument call.
      std::lock_guard finish_lock(havok_finish_mutex);
      if(stopped.exchange(true,std::memory_order_acq_rel))return;
      havok_store.reset();
    }
    // IRenderDevice::IdleGPU() does not flush an immediate context. The
    // context-level wait submits outstanding work and waits for its completion.
    try {if(immediate_context)immediate_context->WaitForIdle();} catch(...) {}
    world_stream.reset();
    if(texture_residency)texture_residency->Clear();
    texture_residency.reset();
    mesh_upload.reset();
    texture_assets.reset();
  }
};

NativeOriginalArcGameRuntime::NativeOriginalArcGameRuntime(
    const std::filesystem::path& selected_root,
    Diligent::IRenderDevice* vulkan_device,
    Diligent::IDeviceContext* immediate_context)
    :state_(std::make_unique<State>(selected_root,vulkan_device,immediate_context)) {}

NativeOriginalArcGameRuntime::~NativeOriginalArcGameRuntime() noexcept {
  ShutdownAfterGpuCompletion();
}

const std::filesystem::path&
NativeOriginalArcGameRuntime::GameDataRoot() const noexcept {
  static const std::filesystem::path empty;
  return state_?state_->root:empty;
}

const source::GraphicsArchivePaths&
NativeOriginalArcGameRuntime::Archives() const noexcept {
  static const source::GraphicsArchivePaths empty;
  return state_?state_->archives:empty;
}

std::size_t NativeOriginalArcGameRuntime::ModelCount() const noexcept {
  return state_?state_->model_count:0u;
}

std::size_t NativeOriginalArcGameRuntime::TextureCount() const noexcept {
  return state_?state_->texture_count:0u;
}

std::size_t NativeOriginalArcGameRuntime::StreamTextureCount() const noexcept {
  return state_?state_->stream_texture_count:0u;
}

const hulk::eor::reflection::OriginalClassCatalog&
NativeOriginalArcGameRuntime::OriginalClasses() const {
  if(!state_ || state_->stopped.load(std::memory_order_acquire))
    throw std::logic_error("Original USA class catalog is unavailable after runtime shutdown");
  return state_->original_classes;
}

std::size_t NativeOriginalArcGameRuntime::DatasetResourceCount() const noexcept {
  return state_ && state_->dataset_archive
      ?state_->dataset_archive->ResourceCount():0u;
}

const std::map<std::string,std::vector<Resource>>&
NativeOriginalArcGameRuntime::DatasetIndexedGroups() const noexcept {
  static const std::map<std::string,std::vector<Resource>> empty;
  return state_ && !state_->stopped.load(std::memory_order_acquire) &&
      state_->dataset_archive ? state_->dataset_archive->IndexedGroups() : empty;
}

const source::IndexedArchiveInventory&
NativeOriginalArcGameRuntime::ArchiveInventory() const noexcept {
  static const source::IndexedArchiveInventory empty;
  return state_ && !state_->stopped.load(std::memory_order_acquire)?state_->archive_inventory:empty;
}
std::vector<std::byte> NativeOriginalArcGameRuntime::ReadIndexedArchiveResource(
    std::string_view group,std::uint32_t resource_hash,std::size_t maximum_size) const {
  if(!state_ || state_->stopped.load(std::memory_order_acquire))
    throw std::logic_error("Original USA archive inventory is unavailable or the runtime is shut down");
  return state_->archive_inventory.Read(group,resource_hash,maximum_size);
}

std::vector<std::byte> NativeOriginalArcGameRuntime::ReadPackedDatasetResource(
    std::uint32_t resource_hash) const {
  if(!state_ || state_->stopped || !state_->dataset_archive)
    throw std::logic_error("Original USA Dataset archive is unavailable or the runtime is shut down");
  return state_->dataset_archive->ReadPackedResource(resource_hash);
}

dataset::DecodedDatasetResource
NativeOriginalArcGameRuntime::ReadDecodedDatasetResource(
    std::uint32_t resource_hash,
    const dataset::DatasetResourceLimits& limits) const {
  if(!state_ || state_->stopped || !state_->dataset_archive)
    throw std::logic_error("Original USA Dataset archive is unavailable or the runtime is shut down");
  return state_->dataset_archive->ReadDecodedResource(resource_hash, limits);
}

dataset::OwnedDatasetDocument
NativeOriginalArcGameRuntime::ReadParsedDatasetResource(
    std::uint32_t resource_hash,
    const dataset::DatasetResourceLimits& resource_limits,
    const dataset::ParseLimits& parse_limits) const {
  // Decode and parse from the same authenticated USA archive source. The
  // returned document owns the group stream; no borrowed parser span escapes.
  auto document = dataset::OwnDatasetDocument(
      ReadDecodedDatasetResource(resource_hash, resource_limits),
      dataset::ByteOrder::BigEndian, parse_limits);
  dataset::ValidateDatasetDocumentAgainstIndexGroups(
      document, state_->dataset_archive->IndexedGroups());
  return document;
}

std::vector<dataset::BruceBreakableQuickData>
NativeOriginalArcGameRuntime::ReadBruceBreakableQuickDatas(
    std::uint32_t resource_hash,
    const dataset::DatasetResourceLimits& resource_limits,
    const dataset::ParseLimits& parse_limits) const {
  if (!state_ || state_->stopped || !state_->dataset_archive)
    throw std::logic_error(
        "Original USA Dataset archive is unavailable or the runtime is shut down");
  const auto document = ReadParsedDatasetResource(
      resource_hash, resource_limits, parse_limits);
  return dataset::DecodeBruceBreakableQuickDataGroup(
      document, state_->dataset_archive->IndexedGroups());
}

std::optional<dataset::BruceBreakableQuickData>
NativeOriginalArcGameRuntime::ReadBruceBreakableQuickDataResource(
    std::uint32_t quickdata_resource_hash) const {
  if(!state_ || state_->stopped.load(std::memory_order_acquire) ||
     !state_->dataset_archive)
    throw std::logic_error(
        "Original USA QuickDatas archive is unavailable or the runtime is shut down");
  const auto raw=state_->archive_inventory.Read("QuickDatas",quickdata_resource_hash);
  return dataset::DecodeBruceBreakableQuickData(
      raw,state_->dataset_archive->IndexedGroups(),quickdata_resource_hash);
}

dataset::DatasetReferenceDocument
NativeOriginalArcGameRuntime::ReadDatasetReferenceList(
    std::uint32_t resource_hash,
    const dataset::DatasetResourceLimits& resource_limits,
    const dataset::DatasetReferenceLimits& reference_limits) const {
  return dataset::ParseDatasetReferenceList(
      ReadDecodedDatasetResource(resource_hash, resource_limits),
      reference_limits);
}

NativeDatasetHavokImage
NativeOriginalArcGameRuntime::LoadDatasetHavokImage(
    std::uint32_t dataset_resource_hash,
    std::uint32_t embedded_resource_hash,
    havok::DatasetPackfileKind kind,
    const dataset::DatasetResourceLimits& resource_limits,
    const dataset::ParseLimits& parse_limits,
    const havok::DatasetPackfileLimits& envelope_limits) const {
  if (!state_ || state_->stopped || !state_->dataset_archive)
    throw std::logic_error("Original USA Dataset/Havok runtime is unavailable or shut down");
  auto document = ReadParsedDatasetResource(
      dataset_resource_hash, resource_limits, parse_limits);
  // The USA cylinder finish updates one shared coefficient across resource
  // loads. Serialize this stateful stage while leaving archive decoding above
  // free to run concurrently.
  std::lock_guard finish_lock(state_->havok_finish_mutex);
  if(state_->stopped.load(std::memory_order_acquire) || !state_->havok_store)
    throw std::logic_error(
        "Original USA Dataset/Havok runtime shut down during resource decoding");
  return havok::LoadDatasetHavokImageFromDocument(
      document, embedded_resource_hash, kind, *state_->havok_store,
      state_->havok_cylinder_finish_state, envelope_limits);
}

std::vector<NativeDatasetHavokImage>
NativeOriginalArcGameRuntime::LoadBruceBreakableHavokImagesFromReferences(
    const dataset::OwnedDatasetDocument& document,
    std::span<const dataset::BruceBreakableHavokResourceReference> references,
    const havok::DatasetPackfileLimits& envelope_limits) const {
  if(!state_ || state_->stopped.load(std::memory_order_acquire) ||
     !state_->dataset_archive)
    throw std::logic_error(
        "Original USA Dataset/Havok runtime is unavailable or shut down");

  // Revalidate the exact source Dataset against the paired USA index before
  // accepting any nested resource ID. References are supplied by the typed
  // BruceBreakable decoder in the friend NativePcGameSession composition.
  dataset::ValidateDatasetDocumentAgainstIndexGroups(
      document,state_->dataset_archive->IndexedGroups());
  std::vector<NativeDatasetHavokImage> images;
  images.reserve(references.size());
  if(references.empty())return images;

  // The original USA cylinder-finish coefficient is shared across every
  // nested image loaded from this Dataset. Keep finish-state publication
  // transactional across the complete nested Havok/HavokMopp batch.
  std::lock_guard finish_lock(state_->havok_finish_mutex);
  if(state_->stopped.load(std::memory_order_acquire) || !state_->havok_store)
    throw std::logic_error(
        "Original USA Dataset/Havok runtime shut down during resource decoding");
  auto next_finish_state=state_->havok_cylinder_finish_state;
  for(const auto& reference:references) {
    images.push_back(havok::LoadDatasetHavokImageFromDocument(
        document,reference.resource_hash,reference.kind,*state_->havok_store,
        next_finish_state,envelope_limits));
  }
  state_->havok_cylinder_finish_state=next_finish_state;
  return images;
}

std::vector<NativeDatasetHavokImage>
NativeOriginalArcGameRuntime::LoadBruceBreakableHavokImages(
    std::uint32_t dataset_resource_hash,
    const dataset::DatasetResourceLimits& resource_limits,
    const dataset::ParseLimits& parse_limits,
    const havok::DatasetPackfileLimits& envelope_limits) const {
  auto document=ReadParsedDatasetResource(
      dataset_resource_hash,resource_limits,parse_limits);
  const auto records=dataset::DecodeBruceBreakableQuickDataGroup(
      document,DatasetIndexedGroups());
  const auto references=
      dataset::CollectBruceBreakableHavokResourceReferences(records);
  return LoadBruceBreakableHavokImagesFromReferences(
      document,references,envelope_limits);
}

void NativeOriginalArcGameRuntime::RequestWorldModels(
    std::span<const std::uint32_t> hashes,bool current_frame) {
  if(!state_ || state_->stopped || !state_->world_stream)
    throw std::logic_error("Original USA game runtime is shut down");
  constexpr std::size_t kMaximumWorldRequests=16384u;
  if(hashes.size()>kMaximumWorldRequests)
    throw std::invalid_argument("Too many original USA world-model requests");
  // Validate the complete batch before NativeWorldStream mutates its queue.
  for(const auto hash:hashes)
    if(!hash || !state_->indexed_model_hashes.contains(hash))
      throw std::invalid_argument(
          "World-model request hash is not present in the authenticated USA Models index");
  state_->world_stream->RequestSourceVerifiedModels(hashes,current_frame);
}

bool NativeOriginalArcGameRuntime::TickSourceVerifiedModels() {
  if(!state_ || state_->stopped || !state_->world_stream)
    throw std::logic_error("Original USA game runtime is shut down");
  return state_->world_stream->TickSourceVerifiedModels();
}

std::shared_ptr<const model::UploadedOriginalModel>
NativeOriginalArcGameRuntime::ResidentModel(std::uint32_t hash) const {
  if(!state_ || state_->stopped || !state_->world_stream)return {};
  auto resident=state_->world_stream->ResidentShared(hash);
  if(!resident)return {};
  auto lease=std::make_shared<State::ResidentModelLease>();
  lease->backend=state_->mesh_upload;
  lease->resident=std::move(resident);
  const auto* value=lease->resident.get();
  // The alias owns the lease, not just the model. Releasing its last reference
  // destroys UploadedNativeMeshBatch first, then its backend owner.
  return std::shared_ptr<const model::UploadedOriginalModel>(lease,value);
}

std::shared_ptr<const model::UploadedOriginalModel>
NativeOriginalArcGameRuntime::LastUploadedModel() const {
  if(!state_ || state_->stopped || !state_->world_stream)return {};
  auto resident=state_->world_stream->LastUploadedOriginalSourceModel();
  if(!resident)return {};
  auto lease=std::make_shared<State::ResidentModelLease>();
  lease->backend=state_->mesh_upload;
  lease->resident=std::move(resident);
  const auto* value=lease->resident.get();
  return std::shared_ptr<const model::UploadedOriginalModel>(lease,value);
}

bool NativeOriginalArcGameRuntime::Failed(std::uint32_t hash) const {
  if(!state_ || state_->stopped || !state_->world_stream)
    throw std::logic_error("Original USA game runtime is shut down");
  return state_->world_stream->Failed(hash);
}

textures::OriginalTextureBatch
NativeOriginalArcGameRuntime::LoadSurfaceTextureCandidates(
    std::uint32_t hash) const {
  if(!state_ || state_->stopped || !state_->world_stream || !state_->texture_assets)
    throw std::logic_error("Original USA game runtime is shut down");
  if(!hash || !state_->indexed_model_hashes.contains(hash))
    throw std::invalid_argument(
        "Surface texture source request is not an indexed USA Models hash");
  const auto resident=state_->world_stream->ResidentShared(hash);
  if(!resident)
    throw std::logic_error(
        "Surface texture candidates require a resident source-authenticated model");
  return state_->texture_assets->LoadSurfaceCandidates(
      resident->original_surface_candidates);
}

void NativeOriginalArcGameRuntime::RetryFailed(std::uint32_t hash) {
  if(!state_ || state_->stopped || !state_->world_stream)
    throw std::logic_error("Original USA game runtime is shut down");
  if(!hash || !state_->indexed_model_hashes.contains(hash))
    throw std::invalid_argument(
        "Retry hash is not present in the authenticated USA Models index");
  state_->world_stream->RetryFailed(hash);
}

std::shared_ptr<const gpu::UploadedEorTexture>
NativeOriginalArcGameRuntime::AcquireTexture(
    std::uint32_t hash,gpu::OriginalTextureColorSpace color_space,
    gpu::OriginalTextureViewKind view) {
  if(!state_ || state_->stopped || !state_->texture_residency)
    throw std::logic_error("Original USA game runtime is shut down");
  return state_->texture_residency->Acquire(hash,color_space,view);
}

Diligent::IRenderDevice* NativeOriginalArcGameRuntime::Device() const noexcept {
  return state_ && !state_->stopped?state_->device.RawPtr():nullptr;
}

Diligent::IDeviceContext*
NativeOriginalArcGameRuntime::ImmediateContext() const noexcept {
  return state_ && !state_->stopped?state_->immediate_context.RawPtr():nullptr;
}

void NativeOriginalArcGameRuntime::ShutdownAfterGpuCompletion() noexcept {
  if(state_)state_->Shutdown();
}

} // namespace hulk::eor::world
