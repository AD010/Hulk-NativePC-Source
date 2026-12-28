#pragma once

// NativePC-only original IND/ARC texture residency. This class uploads only
// immutable, source-authenticated archive textures. It deliberately has no
// dependency on XDK runtime pixel images, guest texture handles or Draw capture.
#include "eor_diligent_texture.h"
#include "eor_original_texture_assets.h"

#include <cstddef>
#include <cstdint>
#include <memory>

namespace Diligent { struct IRenderDevice; }

namespace hulk::eor::gpu {

// Verifies the distinct authenticated source-owner requirements for 2D/array/
// 1D mip chains versus standalone inline cube textures.
bool IsVerifiedOriginalArchiveTextureRequest(
    const textures::OriginalTexture& original,
    OriginalTextureColorSpace source_proven_color_space,
    OriginalTextureViewKind source_proven_view) noexcept;

class DiligentOriginalArchiveTextureResidency final {
 public:
  DiligentOriginalArchiveTextureResidency(
      Diligent::IRenderDevice* device,
      const textures::OriginalXboxTextureAssets& pinned_usa_assets);
  DiligentOriginalArchiveTextureResidency(
      const DiligentOriginalArchiveTextureResidency&)=delete;
  DiligentOriginalArchiveTextureResidency& operator=(
      const DiligentOriginalArchiveTextureResidency&)=delete;
  ~DiligentOriginalArchiveTextureResidency() noexcept;

  // Call only after the material's hash, color space and reflected image
  // dimensionality have been independently proven by native game logic.
  // Candidate surface hashes are not promoted to sampler bindings here.
  std::shared_ptr<const UploadedEorTexture> Acquire(
      std::uint32_t original_hash,
      OriginalTextureColorSpace source_proven_color_space,
      OriginalTextureViewKind source_proven_view=OriginalTextureViewKind::Native2D);

  std::size_t ResidentCount() const noexcept;
  void Clear() noexcept;

 private:
  struct State;
  std::unique_ptr<State> state_;
};

} // namespace hulk::eor::gpu
