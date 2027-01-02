#pragma once

// Canonical native game-data runtime for the authenticated original USA
// INDEX.IND/MODELS.ARC/TEXTURES.ARC/TEXSTREAMS.ARC family. HPK/DDS remains an
// optional cache path. This runtime owns native file readers, a model I/O
// worker, Vulkan mesh buffers and immutable original-texture SRVs; it does
// not implement scene generation, material-pass selection or Present.
#include "eor_diligent_archive_texture_residency.h"
#include "eor_dataset_document.h"
#include "eor_native_dataset_archive.h"
#include "eor_original_class_catalog.h"
#include "eor_bruce_breakable_quickdata.h"
#include "eor_dataset_reference_list.h"
#include "eor_havok_dataset_ingest.h"
#include "eor_havok_native_packfile_image.h"
#include "eor_native_archive_source.h"
#include "eor_original_model_upload.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace Diligent { struct IRenderDevice; struct IDeviceContext; }

namespace hulk::eor::world {

class NativeWorldStream;
class NativePcGameSession;

using NativeDatasetHavokImage = havok::NativeDatasetHavokImage;

// Pure source-index predicate. Only resource hashes already present in the
// authenticated Models group are accepted as runtime world-model requests.
bool IsIndexedOriginalModelHash(
    std::span<const Resource> indexed_models,std::uint32_t hash) noexcept;

class NativeOriginalArcGameRuntime final {
 public:
  NativeOriginalArcGameRuntime(const std::filesystem::path& selected_game_root,
                               Diligent::IRenderDevice* vulkan_device,
                               Diligent::IDeviceContext* immediate_context);
  NativeOriginalArcGameRuntime(const NativeOriginalArcGameRuntime&)=delete;
  NativeOriginalArcGameRuntime& operator=(const NativeOriginalArcGameRuntime&)=delete;
  NativeOriginalArcGameRuntime(NativeOriginalArcGameRuntime&&)=delete;
  NativeOriginalArcGameRuntime& operator=(NativeOriginalArcGameRuntime&&)=delete;
  ~NativeOriginalArcGameRuntime() noexcept;

  [[nodiscard]] const std::filesystem::path& GameDataRoot() const noexcept;
  [[nodiscard]] const source::GraphicsArchivePaths& Archives() const noexcept;
  [[nodiscard]] std::size_t ModelCount() const noexcept;
  [[nodiscard]] std::size_t TextureCount() const noexcept;
  [[nodiscard]] std::size_t StreamTextureCount() const noexcept;
  [[nodiscard]] const hulk::eor::reflection::OriginalClassCatalog& OriginalClasses() const;
  // Exact indexed bytes from the DATASETS.ARC family selected with a SHA-pinned USA IND.
  // This does not claim to decompress or semantically decode Dataset bodies.
  std::size_t DatasetResourceCount() const noexcept;
  // Exact full-USA INDEX groups paired with this runtime's DATASETS.ARC.
  // Borrowed map storage remains valid only until runtime shutdown.
  [[nodiscard]] const std::map<std::string,std::vector<Resource>>&
  DatasetIndexedGroups() const noexcept;
  [[nodiscard]] const source::IndexedArchiveInventory& ArchiveInventory() const noexcept;
  [[nodiscard]] std::vector<std::byte> ReadIndexedArchiveResource(
      std::string_view group,std::uint32_t resource_hash,
      std::size_t maximum_size=256u<<20) const;
  [[nodiscard]] std::vector<std::byte> ReadPackedDatasetResource(std::uint32_t resource_hash) const;
  // Native bounded DEFLATE/ZIP decoding from the same authenticated USA ARC.
  [[nodiscard]] dataset::DecodedDatasetResource ReadDecodedDatasetResource(
      std::uint32_t resource_hash,
      const dataset::DatasetResourceLimits& limits = {}) const;
  // Parses the named-group framing and owns the backing bytes. Record bodies
  // remain opaque; BodyBytes() spans are valid while this returned value lives.
  [[nodiscard]] dataset::OwnedDatasetDocument ReadParsedDatasetResource(
      std::uint32_t resource_hash,
      const dataset::DatasetResourceLimits& resource_limits = {},
      const dataset::ParseLimits& parse_limits = {}) const;

  // Six source-audited USA BruceBreakable QuickData classes. This returns
  // typed, read-only archive data; it does not construct entities or placements.
  [[nodiscard]] std::vector<dataset::BruceBreakableQuickData>
  ReadBruceBreakableQuickDatas(
      std::uint32_t dataset_resource_hash,
      const dataset::DatasetResourceLimits& resource_limits = {},
      const dataset::ParseLimits& parse_limits = {}) const;
  // Direct standalone QUICKDAT.ARC resource. Only the six source-audited
  // BruceBreakable classes become typed data; unrelated QuickData roots
  // remain opaque and return nullopt.
  [[nodiscard]] std::optional<dataset::BruceBreakableQuickData>
  ReadBruceBreakableQuickDataResource(std::uint32_t quickdata_resource_hash) const;
  // USA 826719A0 reference-only Dataset mode. The returned names/IDs are
  // serialized owner references, not resolved native object pointers.
  [[nodiscard]] dataset::DatasetReferenceDocument ReadDatasetReferenceList(
      std::uint32_t resource_hash,
      const dataset::DatasetResourceLimits& resource_limits = {},
      const dataset::DatasetReferenceLimits& reference_limits = {}) const;

  // Both hashes are required: nested Havok IDs recur under different
  // outer Dataset resources in the authenticated USA corpus.
  [[nodiscard]] NativeDatasetHavokImage LoadDatasetHavokImage(
      std::uint32_t dataset_resource_hash,
      std::uint32_t embedded_resource_hash,
      havok::DatasetPackfileKind kind,
      const dataset::DatasetResourceLimits& resource_limits = {},
      const dataset::ParseLimits& parse_limits = {},
      const havok::DatasetPackfileLimits& envelope_limits = {}) const;

  // Decode the six audited BruceBreakable QuickData classes, collect typed
  // (Havok/HavokMopp, hash) references, and load each nested packfile from this
  // exact Dataset resource. Images retain serialized bytes and source-finish
  // plans only; this does not instantiate solver objects or scene entities.
  [[nodiscard]] std::vector<NativeDatasetHavokImage>
  LoadBruceBreakableHavokImages(
      std::uint32_t dataset_resource_hash,
      const dataset::DatasetResourceLimits& resource_limits = {},
      const dataset::ParseLimits& parse_limits = {},
      const havok::DatasetPackfileLimits& envelope_limits = {}) const;

  // Hashes must come from a separate authenticated native world/scene owner.
  // This API does not enumerate a world from arbitrary archive candidates.
  void RequestWorldModels(std::span<const std::uint32_t> original_hashes,
                          bool current_frame=false);
  bool TickSourceVerifiedModels();
  // Read-only ownership of the source model after it becomes GPU-resident.
  // UploadedOriginalModel retains original surface/material texture candidates.
  [[nodiscard]] std::shared_ptr<const model::UploadedOriginalModel>
  ResidentModel(std::uint32_t original_hash) const;
  [[nodiscard]] std::shared_ptr<const model::UploadedOriginalModel>
  LastUploadedModel() const;
  [[nodiscard]] bool Failed(std::uint32_t original_hash) const;
  // Load exact per-surface candidate slots from the same pinned USA
  // TEXTURES.ARC. Candidate slots stay unbound to shader/sampler semantics.
  [[nodiscard]] textures::OriginalTextureBatch
  LoadSurfaceTextureCandidates(std::uint32_t resident_model_hash) const;
  void RetryFailed(std::uint32_t original_hash);
  [[nodiscard]] std::shared_ptr<const gpu::UploadedEorTexture> AcquireTexture(
      std::uint32_t original_hash,
      gpu::OriginalTextureColorSpace source_proven_color_space,
      gpu::OriginalTextureViewKind source_proven_view=
          gpu::OriginalTextureViewKind::Native2D);
  [[nodiscard]] Diligent::IRenderDevice* Device() const noexcept;
  [[nodiscard]] Diligent::IDeviceContext* ImmediateContext() const noexcept;

  // Flush and wait for the owned immediate Vulkan context before model
  // buffers or archive-backed texture SRVs are released. Idempotent and
  // also called by the destructor.
  void ShutdownAfterGpuCompletion() noexcept;

 private:
  friend class NativePcGameSession;
  [[nodiscard]] std::vector<NativeDatasetHavokImage>
  LoadBruceBreakableHavokImagesFromReferences(
      const dataset::OwnedDatasetDocument& document,
      std::span<const dataset::BruceBreakableHavokResourceReference> references,
      const havok::DatasetPackfileLimits& envelope_limits) const;
  struct State;
  std::unique_ptr<State> state_;
};

} // namespace hulk::eor::world
