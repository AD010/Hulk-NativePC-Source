#pragma once
#include "volk.h"
#include "DeviceContextVk.h"
#include "RefCntAutoPtr.hpp"
#include "RenderDevice.h"
#include "PipelineState.h"
#include <array>

namespace Diligent { struct IRenderDevice; struct ITextureView; }
namespace hulk::eor::gpu {
// Transfer one completed native image on its owning queue. No runtime shader compiler.
class VulkanColorTransfer {
 public:
  bool Initialize(Diligent::IRenderDevice* device,Diligent::IDeviceContext* context);
  bool Copy(Diligent::ITextureView* source,Diligent::ITextureView* destination,bool spatial_aa=false);
  bool SpatialAaApplied() const noexcept {return spatial_aa_applied_;}
  bool SpatialAaUnavailable() const noexcept {return spatial_aa_unavailable_;}
 private:
  bool spatial_aa_applied_=false;
  bool spatial_aa_unavailable_=false;
  bool DrawSpatialAa(Diligent::ITextureView* source,Diligent::ITextureView* destination);
  bool DrawXenosGammaPresent(Diligent::ITextureView* source,Diligent::ITextureView* destination);
  Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device_;
  std::array<Diligent::RefCntAutoPtr<Diligent::IPipelineState>,2> spatial_pipelines_;
  std::array<Diligent::RefCntAutoPtr<Diligent::IPipelineState>,2> gamma_present_pipelines_;
  Diligent::RefCntAutoPtr<Diligent::IDeviceContextVk> context_;
  PFN_vkCmdBlitImage blit_=nullptr;
  VkFormatFeatureFlags rgba_=0,bgra_=0;
};
}
