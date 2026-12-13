#pragma once
#include "volk.h"
#include "DeviceContextVk.h"
#include "RefCntAutoPtr.hpp"
#include "RenderDevice.h"
#include "PipelineState.h"
#include "eor_native_image_transfer.h"
#include "eor_xenos_gamma_target_caps.h"
#include <array>
#include <map>
#include <tuple>

namespace Diligent { struct IRenderDevice; struct ITextureView; }
namespace hulk::eor::gpu {
// Transfer one completed native image on its owning queue. No runtime shader compiler.
class VulkanColorTransfer {
 public:
  bool Initialize(Diligent::IRenderDevice* device,Diligent::IDeviceContext* context);
  bool Copy(Diligent::ITextureView* source,Diligent::ITextureView* destination,bool spatial_aa=false);
  bool CopyXenosGammaRegion(Diligent::ITextureView* source,
      Diligent::ITextureView* destination,const NativeTransferRegion& region);
  bool SupportsXenosGammaTarget(uint32_t samples) const noexcept;
  bool SpatialAaApplied() const noexcept {return spatial_aa_applied_;}
  bool SpatialAaUnavailable() const noexcept {return spatial_aa_unavailable_;}
 private:
  bool spatial_aa_applied_=false;
  bool spatial_aa_unavailable_=false;
  bool DrawSpatialAa(Diligent::ITextureView* source,Diligent::ITextureView* destination);
  bool DrawXenosGammaPresent(Diligent::ITextureView* source,
      Diligent::ITextureView* destination,const NativeTransferRegion& region);
  Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device_;
  std::array<Diligent::RefCntAutoPtr<Diligent::IPipelineState>,2> spatial_pipelines_;
  std::map<std::tuple<int32_t,int32_t,uint32_t,uint32_t>,
      Diligent::RefCntAutoPtr<Diligent::IPipelineState>> gamma_present_pipelines_;
  Diligent::RefCntAutoPtr<Diligent::IDeviceContextVk> context_;
  PFN_vkCmdBlitImage blit_=nullptr;
  VkFormatFeatureFlags rgba_=0,bgra_=0;
  XenosGammaTargetCapabilities gamma_target_caps_{};
};
}
