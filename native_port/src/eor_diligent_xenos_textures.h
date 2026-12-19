#pragma once
// Host Vulkan-compatible DiligentCore upload from authenticated original
// Xbox texture resources. The PC package upload API lives separately.
#include "eor_diligent_texture.h"
#include "eor_original_texture_assets.h"
#include "eor_xenos_texture_mips.h"
#include <span>
namespace hulk::eor::gpu {
UploadedEorTexture UploadExplicitOriginalTexture(
    Diligent::IRenderDevice* host_device,
    const textures::OriginalTexture& original,
    textures::XenosTextureFormat xenos_format,
    OriginalTextureColorSpace color_space,
    std::span<const textures::SourceMipLayout> proven_mip_layout,
    OriginalTextureViewKind proven_view_kind=OriginalTextureViewKind::Native2D);
UploadedEorTexture UploadVerifiedOriginalTexture(
    Diligent::IRenderDevice* host_device,
    const textures::OriginalTexture& original,
    OriginalTextureColorSpace proven_color_space,
    OriginalTextureViewKind proven_view_kind=OriginalTextureViewKind::Native2D);
} // namespace hulk::eor::gpu
