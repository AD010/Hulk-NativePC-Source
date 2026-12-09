#pragma once
#include "eor_native_image_transfer.h"
namespace Diligent { struct TextureDesc; struct IRenderDevice; struct IDeviceContext; struct ITexture; }
namespace hulk::eor::gpu {
NativeTransferImage TransferImage(const Diligent::TextureDesc& desc) noexcept;
bool SubmitNativeImageTransfer(Diligent::IRenderDevice* device,Diligent::IDeviceContext* context,
    Diligent::ITexture* source,Diligent::ITexture* destination,
    const NativeImageTransfer& transfer);
} // namespace hulk::eor::gpu
