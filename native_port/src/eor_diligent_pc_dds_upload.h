#pragma once
// Upload a CRC-checked, host-native DDS record into a Diligent Vulkan texture.
// No original Xbox resource or guest renderer structures are accepted.
#include "eor_diligent_pc_texture.h"
#include "eor_native_pc_texture_package.h"
namespace Diligent { struct IRenderDevice; }
namespace hulk::eor::gpu {
NativePcUploadedTexture UploadNativePcDdsTexture(
    Diligent::IRenderDevice* host_device,
    textures::NativePcDdsImage image,
    NativePcTextureColorSpace material_color_space,
    NativePcTextureViewKind shader_view_kind=NativePcTextureViewKind::Texture2D);
} // namespace hulk::eor::gpu
