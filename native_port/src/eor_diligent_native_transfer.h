#pragma once
#include "eor_native_image_transfer.h"
namespace Diligent { struct TextureDesc; struct IDeviceContext; struct ITexture; }
namespace hulk::eor::gpu {
NativeTransferImage TransferImage(const Diligent::TextureDesc& desc) noexcept;
bool SubmitNativeImageTransfer(Diligent::IDeviceContext* context,
    Diligent::ITexture* source,Diligent::ITexture* destination,
    Diligent::ITexture* scratch,const NativeImageTransfer& transfer);
} // namespace hulk::eor::gpu
