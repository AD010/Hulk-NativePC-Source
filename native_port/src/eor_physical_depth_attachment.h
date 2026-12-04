#pragma once
// Host attachment selection is independent of the authenticated source
// depth representation. Retain D24S8 when available; Vulkan guarantees
// at least one of D24S8 and D32FloatS8. The latter preserves depth/stencil
// operations but has different depth precision. Never drop stencil.
#include "RenderDevice.h"
#include "PipelineState.h"
#include <cstdint>
namespace hulk::eor::gpu {
// The two physical packed formats both expose a float depth aspect and
// an unsigned 8-bit stencil aspect. Relayout is a shader read/write,
// not a bitwise image copy: source view format and destination DSV
// format are independently selected. Logical D24 precision is retained
// where supported; the existing D32S8 fallback has different precision.
struct PhysicalDepthStencilAspectViews {
  Diligent::TEXTURE_FORMAT depth=Diligent::TEX_FORMAT_UNKNOWN;
  Diligent::TEXTURE_FORMAT stencil=Diligent::TEX_FORMAT_UNKNOWN;
};
inline constexpr PhysicalDepthStencilAspectViews GetPhysicalDepthStencilAspectViews(
    Diligent::TEXTURE_FORMAT format) noexcept {
  using namespace Diligent;
  if(format==TEX_FORMAT_D24_UNORM_S8_UINT)
    return {TEX_FORMAT_R24_UNORM_X8_TYPELESS,TEX_FORMAT_X24_TYPELESS_G8_UINT};
  if(format==TEX_FORMAT_D32_FLOAT_S8X24_UINT)
    return {TEX_FORMAT_R32_FLOAT_X8X24_TYPELESS,TEX_FORMAT_X32_TYPELESS_G8X24_UINT};
  return {};
}
inline constexpr bool SupportsPhysicalDepthStencilRelayout(
    Diligent::TEXTURE_FORMAT source,Diligent::TEXTURE_FORMAT destination) noexcept {
  return GetPhysicalDepthStencilAspectViews(source).depth!=Diligent::TEX_FORMAT_UNKNOWN &&
      GetPhysicalDepthStencilAspectViews(destination).depth!=Diligent::TEX_FORMAT_UNKNOWN;
}
inline Diligent::TEXTURE_FORMAT SelectPhysicalDepthAttachment(
    Diligent::IRenderDevice* device,Diligent::TEXTURE_FORMAT logical,
    uint32_t samples) {
  using namespace Diligent;
  if(!device || !samples)return TEX_FORMAT_UNKNOWN;
  const auto supported=[&](TEXTURE_FORMAT format) {
    const auto& caps=device->GetTextureFormatInfoExt(format);
    return (caps.BindFlags&BIND_DEPTH_STENCIL) && (caps.SampleCounts&samples);
  };
  if(logical==TEX_FORMAT_UNKNOWN)return logical;
  if(supported(logical))return logical;
  if(logical==TEX_FORMAT_D24_UNORM_S8_UINT &&
     supported(TEX_FORMAT_D32_FLOAT_S8X24_UINT))
    return TEX_FORMAT_D32_FLOAT_S8X24_UINT;
  return TEX_FORMAT_UNKNOWN;
}
inline bool SelectPhysicalPipelineDepth(Diligent::IRenderDevice* device,
    Diligent::GraphicsPipelineDesc& graphics) {
  if(graphics.DSVFormat==Diligent::TEX_FORMAT_UNKNOWN)return true;
  const auto physical=SelectPhysicalDepthAttachment(device,graphics.DSVFormat,
      graphics.SmplDesc.Count);
  if(physical==Diligent::TEX_FORMAT_UNKNOWN)return false;
  graphics.DSVFormat=physical;
  return true;
}
}
