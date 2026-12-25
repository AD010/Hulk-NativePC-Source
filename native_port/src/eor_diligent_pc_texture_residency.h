#pragma once
// Optional DDS-cache residency for offline conversion/QA. The standard
// NativePC renderer uses DiligentOriginalTextureResidency from original
// TEXTURES.ARC and TEXSTREAMS.ARC instead.
#include "eor_diligent_pc_dds_upload.h"
#include "eor_native_texture_retention.h"
#include <cstddef>
#include <cstdint>
#include <memory>
namespace Diligent { struct IRenderDevice; }
namespace hulk::eor::gpu {
class DiligentNativePcTextureResidency final {
 public:
  DiligentNativePcTextureResidency(
      Diligent::IRenderDevice* device,
      const textures::NativePcTexturePackage& package);
  DiligentNativePcTextureResidency(const DiligentNativePcTextureResidency&)=delete;
  DiligentNativePcTextureResidency& operator=(const DiligentNativePcTextureResidency&)=delete;
  ~DiligentNativePcTextureResidency() noexcept;
  std::shared_ptr<const NativePcUploadedTexture> Acquire(
      uint32_t original_texture_hash,
      NativePcTextureColorSpace material_color_space,
      NativePcTextureViewKind shader_view_kind=NativePcTextureViewKind::Texture2D);
  size_t ResidentCount() const noexcept;
  void Clear() noexcept;
 private:
  struct State;
  std::unique_ptr<State> state_;
};
} // namespace hulk::eor::gpu
