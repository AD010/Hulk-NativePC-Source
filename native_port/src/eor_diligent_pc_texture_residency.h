#pragma once
// Standalone PC resource residency. This API has no OriginalXboxTextureAssets,
// XDK runtime images, guest fetch declarations or archive dependencies.
#include "eor_diligent_pc_dds_upload.h"
#include "eor_archive_texture_retention.h"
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
  std::shared_ptr<const UploadedEorTexture> Acquire(
      uint32_t original_texture_hash,
      OriginalTextureColorSpace material_color_space,
      OriginalTextureViewKind shader_view_kind=OriginalTextureViewKind::Native2D);
  size_t ResidentCount() const noexcept;
  void Clear() noexcept;
 private:
  struct State;
  std::unique_ptr<State> state_;
};
} // namespace hulk::eor::gpu
