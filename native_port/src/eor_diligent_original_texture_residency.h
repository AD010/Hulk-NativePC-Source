#pragma once

// Transitional USA archive-backed texture residency. This class is deliberately
// not part of the NativePC production GPU target; it exists only for explicit
// source comparison and compatibility builds.
#include "eor_diligent_texture_residency.h"
#include "eor_original_texture_assets.h"

namespace hulk::eor::gpu {

class DiligentOriginalTextureResidency final : public DiligentEorTextureResidency {
 public:
  DiligentOriginalTextureResidency(
      Diligent::IRenderDevice* device,
      const textures::OriginalXboxTextureAssets& pinned_usa_assets);
  DiligentOriginalTextureResidency(const DiligentOriginalTextureResidency&)=delete;
  DiligentOriginalTextureResidency& operator=(const DiligentOriginalTextureResidency&)=delete;
  ~DiligentOriginalTextureResidency() noexcept;

  std::shared_ptr<const UploadedEorTexture> Acquire(
      uint32_t original_hash,
      OriginalTextureColorSpace source_proven_color_space,
      OriginalTextureViewKind shader_reflected_view);
  std::vector<OriginalDiligentSampler> BindMaterial(
      std::span<const VerifiedNativeMaterialImage> source_proven) override;
  std::size_t ResidentCount() const noexcept override;
  void Clear() noexcept override;
 private:
  struct State;
  std::unique_ptr<State> state_;
};

} // namespace hulk::eor::gpu
