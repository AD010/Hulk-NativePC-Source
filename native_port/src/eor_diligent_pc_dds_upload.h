#pragma once
// Upload a CRC-checked, host-native DDS record into a Diligent Vulkan texture.
// No original Xbox resource or guest renderer structures are accepted.
#include "eor_diligent_texture.h"
#include "eor_native_pc_texture_package.h"
namespace hulk::eor::gpu {
UploadedEorTexture UploadNativePcDdsTexture(
    Diligent::IRenderDevice* host_device,
    textures::NativePcDdsImage image,
    OriginalTextureColorSpace material_color_space,
    OriginalTextureViewKind shader_view_kind=OriginalTextureViewKind::Native2D);
} // namespace hulk::eor::gpu
