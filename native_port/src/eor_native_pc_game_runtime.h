#pragma once
// Composition root for the zero-Xbox NativePC resource runtime.
// Owns the package catalog, Vulkan mesh/texture residency, AOT shader bank,
// and asynchronous host model stream. It does not claim to implement the
// game simulation, scene/material selection, or the final frame loop.
#include "eor_native_pc_game_data.h"
#include <filesystem>
#include <memory>
#include <span>
#include <vector>

namespace Diligent { struct IRenderDevice; struct IShader; }
namespace hulk::eor::gpu { class DiligentMeshUploadBackend; }

namespace hulk::eor::world {

class NativePcGameRuntime final {
 public:
  // install_root must contain models.hpk, textures.hpk, hulk_shader_bank.bin,
  // HEORMAT2.bin, HEORREF1.bin and HEORSMP1.bin. LOD tiers, when supplied,
  // must be source-authenticated; an empty list enables source-owned model
  // requests without inventing camera-distance tiers.
  NativePcGameRuntime(const std::filesystem::path& install_root,
                      Diligent::IRenderDevice* vulkan_device,
                      std::vector<LodTier> verified_lod_tiers={},
                      LodPolicy policy={});
  NativePcGameRuntime(const NativePcGameRuntime&)=delete;
  NativePcGameRuntime& operator=(const NativePcGameRuntime&)=delete;
  NativePcGameRuntime(NativePcGameRuntime&&)=delete;
  NativePcGameRuntime& operator=(NativePcGameRuntime&&)=delete;
  ~NativePcGameRuntime() noexcept;

  [[nodiscard]] std::size_t ModelCount() const noexcept;
  [[nodiscard]] std::size_t TextureCount() const noexcept;
  [[nodiscard]] std::size_t SurfaceCount() const noexcept;
  [[nodiscard]] std::size_t TextureReferenceCount() const noexcept;
  [[nodiscard]] std::size_t MissingTextureReferenceCount() const noexcept;

  // All methods below are render-thread operations except RequestWorldModels,
  // which only queues immutable model hashes for the I/O worker.
  void RequestWorldModels(std::span<const std::uint32_t> original_hashes,
                          bool current_draw=false);
  [[nodiscard]] LodDecision Tick(double camera_distance_world_units);
  [[nodiscard]] bool TickSourceVerifiedModels();
  [[nodiscard]] NativeWorldStream& WorldStream();
  // The scene/material renderer resolves these owned handles on the same
  // Vulkan device generation; no raw guest/Xenos buffer is exposed.
  [[nodiscard]] gpu::DiligentMeshUploadBackend& MeshUploadBackend();
  [[nodiscard]] Diligent::IRenderDevice* Device() const noexcept;

  [[nodiscard]] std::shared_ptr<const gpu::NativePcUploadedTexture> AcquireTexture(
      std::uint32_t original_hash,
      gpu::NativePcTextureColorSpace color_space,
      gpu::NativePcTextureViewKind view=gpu::NativePcTextureViewKind::Texture2D);
  [[nodiscard]] Diligent::IShader* AcquireAotShader(
      const aot::Digest& original_source_sha256,aot::Stage stage);
  [[nodiscard]] bool HasEffectPassCandidate(
      std::uint32_t effect_hash,std::uint32_t pass_index,
      const aot::Digest& vertex,const aot::Digest& pixel) const noexcept;
  [[nodiscard]] const aot::ReflectedShader* FindShaderReflection(
      const aot::Digest& source,aot::Stage stage) const noexcept;
  [[nodiscard]] const std::vector<aot::OriginalXdkShaderSampler>*
  FindXdkSamplerDeclarations(const aot::Digest& source,aot::Stage stage) const noexcept;

  // Waits for Vulkan work to retire, then releases model buffers, texture SRVs
  // and AOT modules in dependency order. Safe to call more than once.
  void ShutdownAfterGpuCompletion() noexcept;

 private:
  struct State;
  std::unique_ptr<State> state_;
};

} // namespace hulk::eor::world
