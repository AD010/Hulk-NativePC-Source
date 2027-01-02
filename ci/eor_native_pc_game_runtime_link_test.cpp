#include "../native_port/src/eor_native_pc_game_runtime.h"
#include "../native_port/src/eor_native_pc_game_session.h"

#include <filesystem>
#include <memory>
#include <span>
#include <cstdint>
#include <vector>

namespace {
using namespace hulk::eor::world;

using RuntimeFactory = NativePcGameRuntime* (*)(
    const std::filesystem::path&,Diligent::IRenderDevice*,
    std::vector<LodTier>,LodPolicy);
using RuntimeDestroy = void (*)(NativePcGameRuntime*);

NativePcGameRuntime* ConstructRuntime(
    const std::filesystem::path& root,Diligent::IRenderDevice* device,
    std::vector<LodTier> tiers,LodPolicy policy) {
  return new NativePcGameRuntime(root,device,std::move(tiers),policy);
}
void DestroyRuntime(NativePcGameRuntime* runtime) {
  delete runtime;
}

// Keep relocations to the out-of-line constructor, destructor and public
// runtime operations. The test never calls them and creates no Vulkan device;
// linking this executable nevertheless forces the NativePcGameRuntime object
// and its transitive dependencies into a real Windows PE link.
RuntimeFactory volatile g_construct=&ConstructRuntime;
RuntimeDestroy volatile g_destroy=&DestroyRuntime;
using TickMethod=LodDecision (NativePcGameRuntime::*)(double);
TickMethod volatile g_tick=&NativePcGameRuntime::Tick;
using SourceTickMethod=bool (NativePcGameRuntime::*)();
SourceTickMethod volatile g_source_tick=&NativePcGameRuntime::TickSourceVerifiedModels;
using TextureCountMethod=std::size_t (NativePcGameRuntime::*)() const noexcept;
TextureCountMethod volatile g_texture_count=&NativePcGameRuntime::TextureCount;
using ShutdownMethod=void (NativePcGameRuntime::*)() noexcept;
ShutdownMethod volatile g_shutdown=&NativePcGameRuntime::ShutdownAfterGpuCompletion;
}

// Session declarations below intentionally live in global scope so their
// function-pointer relocations are retained by the standalone link test.
using hulk::eor::Resource;
namespace dataset = hulk::eor::dataset;
using namespace hulk::eor::world;

// The canonical source path is composed into one NativePC session:
// original USA ARC runtime + the complete AOT/effect/reflection/sampler bank.
// Taking these addresses forces the real composition object and its transitive
// archive/Vulkan dependencies into the same native link graph.
using OriginalClassCatalogAccessor = const hulk::eor::reflection::OriginalClassCatalog& (NativeOriginalArcGameRuntime::*)() const;
OriginalClassCatalogAccessor volatile g_original_classes=&NativeOriginalArcGameRuntime::OriginalClasses;
namespace havok = hulk::eor::havok;
using LoadBreakableHavokImages = std::vector<NativeDatasetHavokImage>
    (NativeOriginalArcGameRuntime::*)(
        std::uint32_t,const dataset::DatasetResourceLimits&,
        const dataset::ParseLimits&,const havok::DatasetPackfileLimits&) const;
LoadBreakableHavokImages volatile g_archive_load_breakable_havok_images =
    &NativeOriginalArcGameRuntime::LoadBruceBreakableHavokImages;

using SessionFactory = NativePcGameSession* (*)(
    const std::filesystem::path&,const std::filesystem::path&,
    Diligent::IRenderDevice*,Diligent::IDeviceContext*);
NativePcGameSession* ConstructSession(
    const std::filesystem::path& game_root,const std::filesystem::path& shader_root,
    Diligent::IRenderDevice* device,Diligent::IDeviceContext* context) {
  return new NativePcGameSession(game_root,shader_root,device,context);
}
void DestroySession(NativePcGameSession* session) { delete session; }
SessionFactory volatile g_session_construct=&ConstructSession;
void (*volatile g_session_destroy)(NativePcGameSession*)=&DestroySession;
using SessionRequest=void (NativePcGameSession::*)(
    std::span<const std::uint32_t>,bool);
SessionRequest volatile g_session_request=&NativePcGameSession::RequestWorldModels;
using SessionTick=bool (NativePcGameSession::*)();
using SessionClassCatalog=const hulk::eor::reflection::OriginalClassCatalog& (NativePcGameSession::*)() const;
SessionClassCatalog volatile g_session_class_catalog=&NativePcGameSession::OriginalClasses;
using SessionFailedModel=bool (NativePcGameSession::*)(std::uint32_t) const;
SessionFailedModel volatile g_session_failed_model=&NativePcGameSession::FailedWorldModel;
using SessionRetryModel=void (NativePcGameSession::*)(std::uint32_t);
SessionRetryModel volatile g_session_retry_model=&NativePcGameSession::RetryFailedWorldModel;
SessionTick volatile g_session_tick=&NativePcGameSession::TickSourceVerifiedModels;
using SessionShutdown=void (NativePcGameSession::*)() noexcept;
SessionShutdown volatile g_session_shutdown=&NativePcGameSession::ShutdownAfterGpuCompletion;

using ArchiveRuntimeAccessor=NativeOriginalArcGameRuntime& (NativePcGameSession::*)();
ArchiveRuntimeAccessor volatile g_session_archive_runtime=
    &NativePcGameSession::OriginalArchiveRuntime;
using AotPackageAccessor=NativePcAotShaderPackage& (NativePcGameSession::*)();
AotPackageAccessor volatile g_session_aot_package=&NativePcGameSession::AotPackage;
using DatasetGroupsAccessor=const std::map<std::string,std::vector<Resource>>&
    (NativePcGameSession::*)() const;
DatasetGroupsAccessor volatile g_session_dataset_groups=
    &NativePcGameSession::DatasetIndexedGroups;
using ResolvedDatasetRefs=dataset::ResolvedDatasetReferenceGraph
    (NativePcGameSession::*)(std::uint32_t,const dataset::DatasetResourceLimits&,
                            const dataset::DatasetReferenceLimits&) const;
ResolvedDatasetRefs volatile g_session_resolved_dataset_refs=
    &NativePcGameSession::ReadResolvedDatasetReferences;
using PrefetchResolvedModelRefs = std::vector<std::uint32_t>
    (NativePcGameSession::*)(const dataset::ResolvedDatasetReferenceGraph&,bool);
PrefetchResolvedModelRefs volatile g_session_prefetch_dataset_models=
    &NativePcGameSession::PrefetchResolvedModelReferences;
using PrefetchDatasetModelRefs = std::vector<std::uint32_t>
    (NativePcGameSession::*)(std::uint32_t,
        const dataset::DatasetResourceLimits&,
        const dataset::DatasetReferenceLimits&,bool);
PrefetchDatasetModelRefs volatile g_session_prefetch_dataset_resource_models=
    &NativePcGameSession::PrefetchDatasetModelReferences;
using PrefetchBreakableModels = std::vector<std::uint32_t>
    (NativePcGameSession::*)(std::uint32_t,
        const dataset::DatasetResourceLimits&,const dataset::ParseLimits&,bool);
PrefetchBreakableModels volatile g_session_prefetch_breakable_models=
    &NativePcGameSession::PrefetchBruceBreakableModelReferences;
using PrefetchKnownDatasetModels = std::vector<std::uint32_t>
    (NativePcGameSession::*)(std::uint32_t,const dataset::DatasetResourceLimits&,
        const dataset::ParseLimits&,const dataset::DatasetReferenceLimits&,bool);
PrefetchKnownDatasetModels volatile g_session_prefetch_known_dataset_models=
    &NativePcGameSession::PrefetchKnownDatasetModelAssets;
using LoadKnownDatasetAssetBatch = NativePcDatasetAssetBatch
    (NativePcGameSession::*)(std::uint32_t,const dataset::DatasetResourceLimits&,
        const dataset::ParseLimits&,const dataset::DatasetReferenceLimits&,
        const havok::DatasetPackfileLimits&,bool);
LoadKnownDatasetAssetBatch volatile g_session_load_known_dataset_asset_batch=
    &NativePcGameSession::LoadKnownDatasetAssetBatch;
using BreakableQuickData=std::vector<dataset::BruceBreakableQuickData>
    (NativePcGameSession::*)(std::uint32_t,const dataset::DatasetResourceLimits&,
                            const dataset::ParseLimits&) const;
BreakableQuickData volatile g_session_breakable_quickdata=
    &NativePcGameSession::ReadBruceBreakableQuickDatas;
using SessionLoadBreakableHavokImages = std::vector<NativeDatasetHavokImage>
    (NativePcGameSession::*)(
        std::uint32_t,const dataset::DatasetResourceLimits&,
        const dataset::ParseLimits&,const havok::DatasetPackfileLimits&) const;
SessionLoadBreakableHavokImages volatile g_session_load_breakable_havok_images =
    &NativePcGameSession::LoadBruceBreakableHavokImages;

namespace {
bool TestDatasetAssetBatchLookups() {
  NativePcDatasetAssetBatch batch;
  batch.source_dataset_resource_hash=0xD001u;
  batch.source_dataset_mode=1u;
  if(batch.source_dataset_resource_hash!=0xD001u ||
     batch.source_dataset_mode!=1u)return false;
  dataset::BruceBreakableQuickData quickdata;
  quickdata.resource_id=0xA001u;
  quickdata.source_bytes=96u;
  batch.breakable_quickdatas.push_back(std::move(quickdata));

  NativePcDatasetHavokAsset havok_asset;
  havok_asset.reference.kind=havok::DatasetPackfileKind::Havok;
  havok_asset.reference.resource_hash=0x100u;
  batch.havok_assets.push_back(std::move(havok_asset));

  NativePcDatasetHavokAsset mopp_asset;
  mopp_asset.reference.kind=havok::DatasetPackfileKind::HavokMopp;
  mopp_asset.reference.resource_hash=0x100u;
  batch.havok_assets.push_back(std::move(mopp_asset));

  const auto* owner=batch.FindBreakableQuickData(0xA001u);
  if(!owner || owner->source_bytes!=96u ||
     batch.FindBreakableQuickData(0xA002u))return false;
  const auto* havok_asset_found=
      batch.FindHavokAsset(havok::DatasetPackfileKind::Havok,0x100u);
  const auto* mopp_asset_found=
      batch.FindHavokAsset(havok::DatasetPackfileKind::HavokMopp,0x100u);
  return havok_asset_found && mopp_asset_found &&
      havok_asset_found!=mopp_asset_found &&
      !batch.FindHavokAsset(havok::DatasetPackfileKind::Havok,0x200u);
}
} // namespace

int main() {
  return (!g_construct || !g_destroy || !g_tick || !g_source_tick ||
          !g_texture_count || !g_shutdown || !g_session_construct ||
          !g_session_destroy || !g_session_request || !g_session_tick ||
          !g_session_shutdown || !g_session_archive_runtime ||
          !g_session_aot_package || !g_session_dataset_groups ||
          !g_session_resolved_dataset_refs || !g_session_prefetch_dataset_models ||
          !g_session_prefetch_dataset_resource_models ||
          !g_session_prefetch_breakable_models ||
          !g_session_prefetch_known_dataset_models ||
          !g_session_load_known_dataset_asset_batch ||
          !g_session_breakable_quickdata ||
          !g_archive_load_breakable_havok_images ||
          !g_session_load_breakable_havok_images ||
          !g_session_class_catalog || !g_session_failed_model ||
          !g_session_retry_model || !g_original_classes ||
          !TestDatasetAssetBatchLookups()) ? 1 : 0;
}
