#pragma once
// Win32 native EoR Vulkan device and swapchain owner. This is intentionally
// independent of ReXGlue, Xenia, Xenos PM4, EDRAM and NativeX Device.
// The original game code and verified EoR draw backend can share its
// DiligentCore handles; never create a second swapchain on the same HWND.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include "eor_native_present_contract.h"

namespace Diligent {
struct IRenderDevice;
struct IDeviceContext;
struct ISwapChain;
struct ITextureView;
}
namespace hulk::eor::gpu {
class EorWin32VulkanHost final {
 public:
  EorWin32VulkanHost() noexcept;
  ~EorWin32VulkanHost() noexcept;
  EorWin32VulkanHost(const EorWin32VulkanHost&)=delete;
  EorWin32VulkanHost& operator=(const EorWin32VulkanHost&)=delete;

  // Source is an actual Win32 game HWND. The native host is its exclusive
  // Vulkan swapchain owner; its color is the native surface format (no guest gamma pass).
  bool Create(void* hwnd) noexcept;
  bool ResizeToClient() noexcept;
  bool Present(bool vsync) noexcept;
  // A verified EoR backend must hand off its actual fully resolved,
  // physical-sized color target. Copy exact Vulkan pixels (or accept an
  // already-rendered native backbuffer), then ONE physical Present.
  // No Xenos/EDRAM, NativeX blitter, guest upscaling or second swapchain.
  bool PresentOriginalColor(Diligent::ITextureView* source,bool vsync) noexcept;
  // Render-owner setting, sampled at the final native composite.
  void SetSpatialAa(bool enabled) noexcept;
  bool SpatialAaApplied() const noexcept;
  bool SpatialAaUnavailable() const noexcept;
  // Diagnostic-only. Sample the current real frame before Submit; normal
  // launches never read phase files or scan source matrices for QA.
  bool BeginCloudFrameEvidence(uint64_t sequence) noexcept;
  void SetCloudFrameEvidence(uint32_t perspective,uint32_t archive_models) noexcept;
  bool CompositeOriginalColor(Diligent::ITextureView* source,native::Rect rect,
                              native::Size physical,bool vsync) noexcept;
  void Shutdown() noexcept;
  const std::string& FailureReason() const noexcept { return failure_reason_; }

  Diligent::IRenderDevice* Device() const noexcept;
  Diligent::IDeviceContext* Context() const noexcept;
  Diligent::ISwapChain* SwapChain() const noexcept;
 private:
  struct State;
  std::unique_ptr<State> state_;
  std::string failure_reason_;
};
// The same signature accepted by DiligentEorDirectBackend::CompositeOutput.
// Source-validated EoR Draw output reaches the native Win32 host without a
// NativeX blitter, SDK guest frame or interim 16:9 render texture.
// The callback borrows host; the owner must keep the host alive.
using NativeWin32EorCompositeOutput=std::function<bool(
    Diligent::ITextureView*,native::Rect,native::Size)>;
NativeWin32EorCompositeOutput BindNativeWin32EorVulkanOutput(
    EorWin32VulkanHost& host,bool vsync=false);
// Native physical-pixel output for an existing Vulkan window owner.
// This class borrows only Diligent handles, never a console renderer.
// It deliberately does not resize or present the borrowed swapchain.
class NativeWin32EorBackbuffer final {
 public:
  NativeWin32EorBackbuffer() noexcept;
  ~NativeWin32EorBackbuffer() noexcept;
  NativeWin32EorBackbuffer(const NativeWin32EorBackbuffer&)=delete;
  NativeWin32EorBackbuffer& operator=(const NativeWin32EorBackbuffer&)=delete;
  bool Initialize(Diligent::IRenderDevice*,Diligent::IDeviceContext*,
                  Diligent::ISwapChain*) noexcept;
  bool Composite(Diligent::ITextureView*,native::Rect,native::Size) noexcept;
 private:
  struct State;
  std::unique_ptr<State> state_;
};
} // namespace hulk::eor::gpu
