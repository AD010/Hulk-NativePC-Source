#pragma once
// Original Xbox USA Textures.ARC/TexStreams.ARC -> decoded GPU mip chain ->
// source-owned Vulkan SRV. No PM4, EDRAM, guest GPU texture alias or Xenia.
#include "eor_diligent_material_textures.h"
#include "eor_runtime_pixel_image.h"
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <tuple>
#include <vector>
namespace Diligent { struct IRenderDevice; }
namespace hulk::eor::gpu {
struct VerifiedNativeMaterialImage {
  VerifiedEorSampler original_binding;
  OriginalTextureColorSpace source_proven_color_space=
      OriginalTextureColorSpace::Unknown;
  OriginalTextureViewKind shader_reflected_view=
      OriginalTextureViewKind::Native2D;
  std::shared_ptr<const xdk::RuntimePixelImage> runtime_image;
};

// Both the transitional USA archive reader and the converted NativePC DDS
// package feed the same source-proven sampler binder. Draw/material identity
// remains in VerifiedEorSampler; this interface selects only the host image
// provider and never promotes a candidate texture hash into a Draw witness.
class DiligentEorTextureResidency {
 public:
  virtual ~DiligentEorTextureResidency() noexcept=default;
  virtual std::vector<OriginalDiligentSampler> BindMaterial(
      std::span<const VerifiedNativeMaterialImage> source_proven)=0;
  virtual std::size_t ResidentCount() const noexcept=0;
  virtual void Clear() noexcept=0;
};

// Runtime images produced by a live EoR capture are separate from immutable
// package assets. Both texture providers use this exact validated upload path.
std::shared_ptr<const UploadedEorTexture> UploadOriginalRuntimePixelImage(
    Diligent::IRenderDevice* device,const xdk::RuntimePixelImage& image,
    OriginalTextureViewKind view);


} // namespace hulk::eor::gpu
