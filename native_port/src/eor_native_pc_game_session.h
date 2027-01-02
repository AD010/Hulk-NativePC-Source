#pragma once

// Canonical zero-Xbox NativePC runtime composition.
// Owns the original USA IND/ARC game-data runtime and the matching complete
// ShaderEffects AOT/reflection/sampler package on one Vulkan device generation.
// It does not substitute guest Draw capture for a native scene producer.
#include "eor_native_pc_original_arc_game_runtime.h"
#include "eor_native_pc_aot_shader_package.h"
#include "eor_original_class_catalog.h"
#include "eor_native_dataset_reference_resolver.h"

#include <filesystem>
#include <memory>
#include <span>
#include <cstdint>
#include <vector>

namespace Diligent { struct IRenderDevice; struct IDeviceContext; struct IShader; }

namespace hulk::eor::world {

// One pair preserves exact resource identity alongside its loaded serialized
// Havok image. References are not kept in a parallel vector whose order could
// drift from the image sequence.
struct NativePcDatasetHavokAsset final {
  dataset::BruceBreakableHavokResourceReference reference;
  NativeDatasetHavokImage image;
};

// All typed source-owned assets recovered from one authenticated Dataset
// envelope. Model hashes are queued to the original ARC worker; QuickData is
// read-only metadata; Havok images are serialized snapshots + sidecar plans.
struct NativePcDatasetAssetBatch final {
  // Exact authenticated Dataset source identity and envelope mode used to
  // decode every resource below. Zero hash is never a valid completed batch.
  std::uint32_t source_dataset_resource_hash=0;
  std::uint32_t source_dataset_mode=0;
  std::vector<std::uint32_t> model_resource_hashes;
  std::vector<dataset::BruceBreakableQuickData> breakable_quickdatas;
  std::vector<NativePcDatasetHavokAsset> havok_assets;

  // Look up the exact owner metadata/reference pair retained by this batch.
  // These are source-resource lookups only; they never resolve an entity.
  [[nodiscard]] const dataset::BruceBreakableQuickData*
  FindBreakableQuickData(std::uint32_t quickdata_resource_hash) const noexcept {
    for(const auto& record:breakable_quickdatas)
      if(record.resource_id==quickdata_resource_hash)return &record;
    return nullptr;
  }
  [[nodiscard]] const NativePcDatasetHavokAsset*
  FindHavokAsset(havok::DatasetPackfileKind kind,
                 std::uint32_t resource_hash) const noexcept {
    for(const auto& asset:havok_assets)
      if(asset.reference.kind==kind &&
         asset.reference.resource_hash==resource_hash)return &asset;
    return nullptr;
  }
};

class NativePcGameSession final {
 public:
  // game_data_root must resolve one authenticated USA INDEX.IND/MODELS.ARC/
  // TEXTURES.ARC/TEXSTREAMS.ARC family. shader_pack_root must contain the
  // complete matching HEORSPV1/HEORMAT2/HEORREF1/HEORSMP1 source package.
  // Both runtimes attach to the same physical Vulkan device/context.
  NativePcGameSession(const std::filesystem::path& game_data_root,
                      const std::filesystem::path& shader_pack_root,
                      Diligent::IRenderDevice* device,
                      Diligent::IDeviceContext* immediate_context);
  NativePcGameSession(const NativePcGameSession&)=delete;
  NativePcGameSession& operator=(const NativePcGameSession&)=delete;
  NativePcGameSession(NativePcGameSession&&)=delete;
  NativePcGameSession& operator=(NativePcGameSession&&)=delete;
  ~NativePcGameSession() noexcept;

  [[nodiscard]] bool UsesOriginalArcSource() const noexcept;
  [[nodiscard]] const std::filesystem::path& GameDataRoot() const noexcept;
  [[nodiscard]] const source::GraphicsArchivePaths& Archives() const noexcept;
  [[nodiscard]] std::size_t ModelCount() const noexcept;
  [[nodiscard]] std::size_t TextureCount() const noexcept;
  [[nodiscard]] std::size_t StreamTextureCount() const noexcept;
  [[nodiscard]] std::size_t DatasetResourceCount() const noexcept;
  [[nodiscard]] std::size_t ShaderCount() const noexcept;
  [[nodiscard]] std::size_t EffectCount() const noexcept;
  // Authenticated USA class metadata. Callback tokens remain opaque guest
  // addresses; this accessor exposes class identity/hierarchy only.
  [[nodiscard]] const hulk::eor::reflection::OriginalClassCatalog& OriginalClasses() const;

  // Borrowed access to the session's single-owner archive and AOT subsystems.
  // References become invalid after ShutdownAfterGpuCompletion().
  [[nodiscard]] NativeOriginalArcGameRuntime& OriginalArchiveRuntime();
  [[nodiscard]] const NativeOriginalArcGameRuntime& OriginalArchiveRuntime() const;
  [[nodiscard]] NativePcAotShaderPackage& AotPackage();
  [[nodiscard]] const NativePcAotShaderPackage& AotPackage() const;
  [[nodiscard]] const aot::EffectCatalog& Effects() const;
  [[nodiscard]] const aot::ReflectionBank& Reflection() const;
  [[nodiscard]] const aot::OriginalXdkShaderSamplers& SamplerCatalog() const;
  [[nodiscard]] const std::map<std::string,std::vector<Resource>>&
  DatasetIndexedGroups() const;
  [[nodiscard]] dataset::ResolvedDatasetReferenceGraph
  ReadResolvedDatasetReferences(std::uint32_t dataset_resource_hash,
      const dataset::DatasetResourceLimits& resource_limits={},
      const dataset::DatasetReferenceLimits& reference_limits={}) const;
  // Queue unique, authenticated Models-group resources referenced by an already
  // resolved Dataset graph. This prefetches assets only; it does not infer entity
  // placement, transforms, visibility, or Draw ownership.
  [[nodiscard]] std::vector<std::uint32_t> PrefetchResolvedModelReferences(
      const dataset::ResolvedDatasetReferenceGraph& graph,bool current_frame=false);
  // Decode the exact USA Dataset resource, resolve all owner IDs against its
  // paired INDEX groups, then prefetch only its authenticated Models entries.
  // No level/entity placement or transform data is inferred by this API.
  [[nodiscard]] std::vector<std::uint32_t> PrefetchDatasetModelReferences(
      std::uint32_t dataset_resource_hash,
      const dataset::DatasetResourceLimits& resource_limits={},
      const dataset::DatasetReferenceLimits& reference_limits={},
      bool current_frame=false);
  [[nodiscard]] std::vector<dataset::BruceBreakableQuickData>
  ReadBruceBreakableQuickDatas(std::uint32_t dataset_resource_hash,
      const dataset::DatasetResourceLimits& resource_limits={},
      const dataset::ParseLimits& parse_limits={}) const;
  // Load all unique nested Havok/HavokMopp packfiles referenced by those
  // audited QuickData records, preserving their separate USA INDEX groups.
  // Returned images are serialized snapshots + sidecar plans, not solver objects.
  [[nodiscard]] std::vector<NativeDatasetHavokImage>
  LoadBruceBreakableHavokImages(
      std::uint32_t dataset_resource_hash,
      const dataset::DatasetResourceLimits& resource_limits={},
      const dataset::ParseLimits& parse_limits={},
      const havok::DatasetPackfileLimits& envelope_limits={}) const;
  // Decode only the six source-audited BruceBreakable QuickData classes and
  // prefetch each unique, authenticated stage.model reference through ARC.
  // The QuickData record is not an instance placement or transform.
  [[nodiscard]] std::vector<std::uint32_t> PrefetchBruceBreakableModelReferences(
      std::uint32_t dataset_resource_hash,
      const dataset::DatasetResourceLimits& resource_limits={},
      const dataset::ParseLimits& parse_limits={},bool current_frame=false);
  // Read one authenticated Dataset once and combine every currently typed
  // model source: mode-2 Models owner references plus the six audited
  // BruceBreakable stage.model fields. This is still asset prefetch only;
  // it never treats model refs as entity placements or world transforms.
  [[nodiscard]] std::vector<std::uint32_t> PrefetchKnownDatasetModelAssets(
      std::uint32_t dataset_resource_hash,
      const dataset::DatasetResourceLimits& resource_limits={},
      const dataset::ParseLimits& parse_limits={},
      const dataset::DatasetReferenceLimits& reference_limits={},
      bool current_frame=false);
  // One-pass Dataset asset ingest for a native world owner: authentic model
  // IDs are queued into ARC streaming and the six typed BruceBreakable classes
  // contribute their nested Havok/HavokMopp images from the same document.
  // Does not infer entity instances, placement transforms or collision owners.
  [[nodiscard]] NativePcDatasetAssetBatch LoadKnownDatasetAssetBatch(
      std::uint32_t dataset_resource_hash,
      const dataset::DatasetResourceLimits& resource_limits={},
      const dataset::ParseLimits& parse_limits={},
      const dataset::DatasetReferenceLimits& reference_limits={},
      const havok::DatasetPackfileLimits& envelope_limits={},
      bool current_frame=false);


  // Native world owner calls these with hashes from its recovered scene state.
  // Requests are checked against the authenticated USA Models index before
  // entering the asynchronous archive worker.
  void RequestWorldModels(std::span<const std::uint32_t> original_hashes,
                          bool current_frame=false);
  [[nodiscard]] bool TickSourceVerifiedModels();
  [[nodiscard]] std::shared_ptr<const model::UploadedOriginalModel>
  ResidentModel(std::uint32_t original_hash) const;
  [[nodiscard]] bool FailedWorldModel(std::uint32_t original_hash) const;
  void RetryFailedWorldModel(std::uint32_t original_hash);

  // Original texture residency is keyed by the original indexed USA texture
  // identity. Surface candidate extraction intentionally does not claim that
  // a candidate is a shader sampler binding.
  [[nodiscard]] textures::OriginalTextureBatch
  LoadSurfaceTextureCandidates(std::uint32_t original_model_hash) const;
  [[nodiscard]] std::shared_ptr<const gpu::UploadedEorTexture>
  AcquireTexture(std::uint32_t original_texture_hash,
      gpu::OriginalTextureColorSpace source_proven_color_space,
      gpu::OriginalTextureViewKind source_proven_view=
          gpu::OriginalTextureViewKind::Native2D);

  // Source SHA + stage are the only shader identities admitted to this bank.
  [[nodiscard]] Diligent::IShader* AcquireShader(
      const aot::Digest& original_source_sha256,aot::Stage stage);
  [[nodiscard]] bool HasEffectPassCandidate(
      std::uint32_t effect_hash,std::uint32_t pass_index,
      const aot::Digest& vertex,const aot::Digest& pixel) const noexcept;
  [[nodiscard]] const aot::ReflectedShader* FindShaderReflection(
      const aot::Digest& source,aot::Stage stage) const noexcept;
  [[nodiscard]] const std::vector<aot::OriginalXdkShaderSampler>*
  FindSamplerDeclarations(const aot::Digest& source,aot::Stage stage) const noexcept;

  [[nodiscard]] Diligent::IRenderDevice* Device() const noexcept;
  [[nodiscard]] Diligent::IDeviceContext* ImmediateContext() const noexcept;

  // Stop model I/O, drain the immediate Vulkan context, then release original
  // texture residency and AOT modules in dependency order. Idempotent.
  void ShutdownAfterGpuCompletion() noexcept;

 private:
  struct State;
  std::unique_ptr<State> state_;
};

} // namespace hulk::eor::world
