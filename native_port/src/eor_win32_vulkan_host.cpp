#include "eor_win32_vulkan_host.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "eor_vulkan_color_transfer.h"
#include "EngineFactoryVk.h"
#include "NativeWindow.h"
#include "RefCntAutoPtr.hpp"
#include "DeviceContext.h"
#include "RenderDevice.h"
#include "SwapChain.h"
#ifdef HULK_DILIGENT_PRESENT_RESULT
#include "SwapChainVk.h"
#endif
#include "Texture.h"
#include "TextureView.h"
#include <memory>
#include <exception>
#include <utility>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <array>
#include <vector>
#include <cstring>
#include "eor_cloud_frame_pixels.h"

namespace hulk::eor::gpu {
namespace {
// A 175% Windows scaling setting must not silently turn requested host
// pixels into virtualized logical coordinates during swapchain creation.
// Restore the worker's DPI context after querying the window so the game
// input/menu thread is unaffected.
struct PhysicalClientPixels {
  DPI_AWARENESS_CONTEXT previous=nullptr;
  PhysicalClientPixels() noexcept {
    previous=SetThreadDpiAwarenessContext(
        DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  }
  ~PhysicalClientPixels() noexcept {
    if(previous)SetThreadDpiAwarenessContext(previous);
  }
};

// Diagnostic-only readback from the actual resolved source image. Do
// not require an interactive desktop, and never read a swapchain image
// lacking TRANSFER_SRC usage. Normal game launches do no GPU readback.
struct CloudFrameCapture {
  std::filesystem::path directory;
  unsigned count=0;
  std::array<unsigned,6> phase_counts{},flat_counts{};
  unsigned phase=0;
  uint64_t sequence=0;
  uint32_t perspective=0,archive_models=0;
  bool armed=false;
  std::chrono::steady_clock::time_point next{};
  static constexpr const char* phases[]{"intro","menu","play","move","pause","resume"};
  static constexpr unsigned limits[]{2u,4u,4u,4u,4u,6u};
  void Configure() noexcept {
    try {
      wchar_t value[32768]{};
      const DWORD size=GetEnvironmentVariableW(L"HULK_QA_CAPTURE_DIR",value,32768);
      if(size && size<32768 && std::filesystem::is_directory(value))
        directory=value;
    } catch(...) {}
  }
  bool Begin(uint64_t source_sequence) noexcept {
    armed=false;
    if(directory.empty() || count>=24 || !source_sequence)return false;
    const auto now=std::chrono::steady_clock::now();
    if(now<next)return false;
    next=now+std::chrono::seconds(5);
    try {
      std::ifstream in(directory/"qa-phase.txt");
      std::string label;
      if(!std::getline(in,label))return false;
      for(unsigned i=0;i<phase_counts.size();++i)if(label==phases[i]) {
        // Reserve a separate budget for actual menu/gameplay/pause/resume.
        // Intro cannot exhaust the later readback budget.
        if(phase_counts[i]>=limits[i])return false;
        phase=i;sequence=source_sequence;perspective=0;archive_models=0;
        armed=true;return true;
      }
    } catch(...) {}
    return false;
  }
  bool Due() const noexcept {
    // Preserve late-stage capacity through prolonged loading/black
    // frames. Pause is allowed to contain only authored 2D UI.
    const bool needs_3d=phase==1u || phase==2u || phase==3u || phase==5u;
    return armed && (!needs_3d || perspective || !flat_counts[phase]);
  }
  std::vector<std::byte> Read(Diligent::IRenderDevice* device,
      Diligent::IDeviceContext* context,Diligent::ITexture* image) noexcept {
    using namespace Diligent;
    try {
      if(!device || !context || !image)return {};
      const auto& original=image->GetDesc();
      if(original.Type!=RESOURCE_DIM_TEX_2D || original.SampleCount!=1 ||
         original.ArraySize!=1 || original.MipLevels!=1 ||
         (original.Format!=TEX_FORMAT_BGRA8_UNORM &&
          original.Format!=TEX_FORMAT_RGBA8_UNORM) ||
         !cloudqa::ValidSize(original.Width,original.Height))return {};
      TextureDesc desc{};
      desc.Name="Cloud QA original EoR color readback";
      desc.Type=RESOURCE_DIM_TEX_2D;
      desc.Width=original.Width;
      desc.Height=original.Height;
      desc.Format=original.Format;
      desc.Usage=USAGE_STAGING;
      desc.BindFlags=BIND_NONE;
      desc.CPUAccessFlags=CPU_ACCESS_READ;
      RefCntAutoPtr<ITexture> staging;
      device->CreateTexture(desc,nullptr,&staging);
      if(!staging)return {};
      context->SetRenderTargets(0,nullptr,nullptr,RESOURCE_STATE_TRANSITION_MODE_NONE);
      context->CopyTexture({image,RESOURCE_STATE_TRANSITION_MODE_TRANSITION,
                           staging,RESOURCE_STATE_TRANSITION_MODE_TRANSITION});
      context->WaitForIdle();
      MappedTextureSubresource mapped{};
      context->MapTextureSubresource(staging,0,0,MAP_READ,MAP_FLAG_DO_NOT_WAIT,nullptr,mapped);
      if(!mapped.pData)return {};
      struct Unmap {
        IDeviceContext* ctx;
        ITexture* texture;
        ~Unmap(){ctx->UnmapTextureSubresource(texture,0,0);}
      } unmap{context,staging.RawPtr()};
      return cloudqa::EncodeBmp(static_cast<const std::byte*>(mapped.pData),
          original.Width,original.Height,mapped.Stride,original.Format==TEX_FORMAT_RGBA8_UNORM);
    } catch(...) {return {};}
  }
  void Save(const std::vector<std::byte>& bytes) noexcept {
    if(bytes.empty())return;
    try {
      if(!armed)return;
      auto path=directory/("eor-source-"+std::string(phases[phase])+"-"+
          std::to_string(sequence)+"-"+std::to_string(perspective)+"-"+
          std::to_string(archive_models)+".bmp");
      auto temporary=path; temporary+=L".tmp";
      {
        std::ofstream stream(temporary,std::ios::binary|std::ios::trunc);
        stream.write(reinterpret_cast<const char*>(bytes.data()),
                     static_cast<std::streamsize>(bytes.size()));
        stream.close();
        if(!stream){std::filesystem::remove(temporary);return;}
      }
      std::filesystem::rename(temporary,path);
      ++count;++phase_counts[phase];if(!perspective)++flat_counts[phase];armed=false;
    } catch(...) {}
  }
};
}
struct EorWin32VulkanHost::State {
  HWND hwnd=nullptr;
  Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device;
  Diligent::RefCntAutoPtr<Diligent::IDeviceContext> context;
  Diligent::RefCntAutoPtr<Diligent::ISwapChain> swapchain;
#ifdef HULK_DILIGENT_PRESENT_RESULT
  Diligent::RefCntAutoPtr<Diligent::ISwapChainVk> vulkan_swapchain;
#endif
  VulkanColorTransfer color_transfer;
  bool spatial_aa=false;
  CloudFrameCapture capture;
};
EorWin32VulkanHost::EorWin32VulkanHost() noexcept=default;
EorWin32VulkanHost::~EorWin32VulkanHost() noexcept {Shutdown();}
bool EorWin32VulkanHost::Create(void* window) noexcept {
  const auto fail=[this](const char* message) noexcept {
    try { failure_reason_=message?message:"unknown Vulkan host startup failure"; }
    catch (...) {}
    return false;
  };
  if(state_)return fail("Vulkan host Create called while an existing device is active");
  if(!window)return fail("native Win32 game window handle is null");
  HWND hwnd=static_cast<HWND>(window);
  PhysicalClientPixels physical;
  RECT rect{};
  if(!IsWindow(hwnd) || !GetClientRect(hwnd,&rect) ||
     rect.right<=rect.left || rect.bottom<=rect.top ||
     rect.right-rect.left>16384 || rect.bottom-rect.top>16384)
    return fail("native Win32 game window is invalid or has an unsupported client extent");
  try {
    auto* factory=Diligent::GetEngineFactoryVk();
    if(!factory)return fail("Diligent Vulkan engine factory is unavailable; check the system Vulkan loader and GPU driver");
    auto state=std::make_unique<State>();
    state->hwnd=hwnd;
    Diligent::EngineVkCreateInfo ci{};
    // EoR uses real indexed Draw/PSO state. These are native Vulkan
    // facilities; no guest PM4 processor or Xenos EDRAM surface exists.
    ci.Features.IndependentBlend=Diligent::DEVICE_FEATURE_STATE_ENABLED;
    ci.Features.DepthClamp=Diligent::DEVICE_FEATURE_STATE_OPTIONAL;
    // RECTLIST needs post-vertex expansion. Do not make this feature a
    // startup requirement on adapters that can render ordinary triangles.
    ci.Features.GeometryShaders=Diligent::DEVICE_FEATURE_STATE_OPTIONAL;
    ci.Features.WireframeFill=Diligent::DEVICE_FEATURE_STATE_OPTIONAL;
    ci.Features.TextureCompressionBC=Diligent::DEVICE_FEATURE_STATE_OPTIONAL;
    ci.Features.AsyncShaderCompilation=Diligent::DEVICE_FEATURE_STATE_OPTIONAL;
    ci.NumAsyncShaderCompilationThreads=4;
    ci.DynamicHeapSize=128u<<20;
    ci.DynamicHeapPageSize=1u<<20;
    Diligent::IDeviceContext* contexts[1]{};
    factory->CreateDeviceAndContextsVk(ci,&state->device,contexts);
    state->context.Attach(contexts[0]);
    if(!state->device || !state->context)
      return fail("Vulkan physical-device/device/context creation failed; inspect the preceding Diligent/Vulkan diagnostic for VkResult and adapter rejection");
    Diligent::SwapChainDesc desc{};
    desc.Width=static_cast<Diligent::Uint32>(rect.right-rect.left);
    desc.Height=static_cast<Diligent::Uint32>(rect.bottom-rect.top);
    // Prefer the actual BGRA8 Win32/Vulkan surface format, also observed
    // as vkFormat=44 on the owner's RTX 5070 Ti. Exact-copy presentation
    // still compares the real allocated formats and never guesses.
    desc.ColorBufferFormat=Diligent::TEX_FORMAT_BGRA8_UNORM;
    desc.DepthBufferFormat=Diligent::TEX_FORMAT_UNKNOWN;
    desc.BufferCount=3;
    desc.Usage=Diligent::SWAP_CHAIN_USAGE_RENDER_TARGET;
    Diligent::Win32NativeWindow native{hwnd};
    factory->CreateSwapChainVk(
        state->device,state->context,desc,native,&state->swapchain);
    if(!state->swapchain)
      return fail("Win32 Vulkan surface/swapchain creation failed for the game HWND");
    if(!state->color_transfer.Initialize(state->device,state->context))
      return fail("native Vulkan color-transfer initialization failed: required Vulkan device entry points or RGBA/BGRA formats are unavailable");
#ifdef HULK_DILIGENT_PRESENT_RESULT
    state->vulkan_swapchain=Diligent::RefCntAutoPtr<Diligent::ISwapChainVk>(
        state->swapchain.RawPtr(),Diligent::IID_SwapChainVk);
    if(!state->vulkan_swapchain)
      return fail("Diligent Vulkan swapchain does not expose the required native Vk result interface");
#endif
    state->capture.Configure();
    state_=std::move(state);
    failure_reason_.clear();
    return true;
  } catch (const std::exception& error) {
    try { failure_reason_=std::string("Vulkan host initialization threw: ")+error.what(); }
    catch (...) {}
    return false;
  } catch (...) {
    return fail("Vulkan host initialization threw an unknown exception");
  }
}
bool EorWin32VulkanHost::ResizeToClient() noexcept {
  if(!state_ || !IsWindow(state_->hwnd) || IsIconic(state_->hwnd))return false;
  PhysicalClientPixels physical;
  RECT rect{};
  if(!GetClientRect(state_->hwnd,&rect) ||
     rect.right<=rect.left || rect.bottom<=rect.top ||
     rect.right-rect.left>16384 || rect.bottom-rect.top>16384)
    return false;
  try {
    const auto w=static_cast<Diligent::Uint32>(rect.right-rect.left);
    const auto h=static_cast<Diligent::Uint32>(rect.bottom-rect.top);
    const auto& old=state_->swapchain->GetDesc();
    if(w!=old.Width || h!=old.Height) {
      // Vulkan backbuffers are still referenced by work submitted for the
      // previous frame. Retire that work before replacing the swapchain.
      state_->context->SetRenderTargets(0,nullptr,nullptr,
          Diligent::RESOURCE_STATE_TRANSITION_MODE_NONE);
      state_->context->Flush();
      state_->device->IdleGPU();
      state_->swapchain->Resize(w,h);
    }
    // A driver can defer a resize while the surface is being recreated.
    // Do not let the caller build a whole original target graph and PSOs
    // for a stale swapchain extent, only to reject it later at Present.
    const auto& actual=state_->swapchain->GetDesc();
    // The pinned Vulkan backend defers vkAcquireNextImageKHR until the
    // first GetCurrentBackBufferRTV(). Querying it here (before original
    // Draw/Resolve) defeats that optimization and can block the window
    // thread on the next display refresh. Validate the actual acquired
    // image only in PresentOriginalColor/Present, after scene rendering.
    return actual.Width==w && actual.Height==h;
  } catch (...) {return false;}
}
bool EorWin32VulkanHost::Present(bool vsync) noexcept {
  if(!state_ || !IsWindow(state_->hwnd) || IsIconic(state_->hwnd))return false;
  // Rendering targets the physical buffer captured at BeginScene. A resize
  // between Draw/Resolve and Present invalidates that frame: never resize
  // here and present undefined/stale pixels or start a second frame.
  PhysicalClientPixels physical;
  RECT rect{};
  if(!GetClientRect(state_->hwnd,&rect) ||
     rect.right<=rect.left || rect.bottom<=rect.top)return false;
  try {
    const auto& desc=state_->swapchain->GetDesc();
    if(desc.Width!=static_cast<Diligent::Uint32>(rect.right-rect.left) ||
       desc.Height!=static_cast<Diligent::Uint32>(rect.bottom-rect.top))return false;
    if(!state_->swapchain->GetCurrentBackBufferRTV())return false;
    // Deferred acquire can recreate the swapchain. Never submit a frame
    // against an extent that changed during acquire (including Alt+Tab).
    const auto& acquired=state_->swapchain->GetDesc();
    RECT after{};
    if(IsIconic(state_->hwnd) || !GetClientRect(state_->hwnd,&after) ||
       after.right<=after.left || after.bottom<=after.top ||
       acquired.Width!=static_cast<Diligent::Uint32>(after.right-after.left) ||
       acquired.Height!=static_cast<Diligent::Uint32>(after.bottom-after.top) ||
       after.right-after.left!=rect.right-rect.left ||
       after.bottom-after.top!=rect.bottom-rect.top)return false;
    state_->swapchain->Present(vsync?1u:0u);
#ifdef HULK_DILIGENT_PRESENT_RESULT
    const auto result=state_->vulkan_swapchain->GetLastPresentResult();
    return result==VK_SUCCESS || result==VK_SUBOPTIMAL_KHR;
#else
    return true;
#endif
  } catch (...) {return false;}
}
bool EorWin32VulkanHost::BeginCloudFrameEvidence(uint64_t sequence) noexcept {
  return state_ && state_->capture.Begin(sequence);
}
void EorWin32VulkanHost::SetCloudFrameEvidence(uint32_t perspective,uint32_t archive_models) noexcept {
  if(state_ && state_->capture.armed) {
    state_->capture.perspective=perspective;
    state_->capture.archive_models=archive_models;
  }
}
void EorWin32VulkanHost::SetSpatialAa(bool enabled) noexcept {
  if(state_)state_->spatial_aa=enabled;
}
bool EorWin32VulkanHost::SpatialAaApplied() const noexcept {
  return state_ && state_->color_transfer.SpatialAaApplied();
}
bool EorWin32VulkanHost::SpatialAaUnavailable() const noexcept {
  return state_ && state_->color_transfer.SpatialAaUnavailable();
}
bool EorWin32VulkanHost::PresentOriginalColor(
    Diligent::ITextureView* source,bool vsync) noexcept {
  if(!state_ || !source || !source->GetTexture() ||
     !IsWindow(state_->hwnd) || IsIconic(state_->hwnd))return false;
  PhysicalClientPixels physical;
  RECT rect{};
  if(!GetClientRect(state_->hwnd,&rect) ||
     rect.right<=rect.left || rect.bottom<=rect.top)return false;
  try {
    const auto& desc=state_->swapchain->GetDesc();
    if(desc.Width!=static_cast<Diligent::Uint32>(rect.right-rect.left) ||
       desc.Height!=static_cast<Diligent::Uint32>(rect.bottom-rect.top))
      return false; // the next frame must handle the resize
    auto* current=state_->swapchain->GetCurrentBackBufferRTV();
    // Deferred acquire may recreate the Vulkan swapchain. Revalidate the
    // physical extent and the real RTV before recording the transfer.
    const auto& acquired=state_->swapchain->GetDesc();
    if(!current || acquired.Width!=static_cast<Diligent::Uint32>(rect.right-rect.left) ||
       acquired.Height!=static_cast<Diligent::Uint32>(rect.bottom-rect.top))return false;
    // Keep the exact acquired RTV alive until the transfer and final
    // identity check finish, even if deferred acquire recreates images.
    Diligent::RefCntAutoPtr<Diligent::ITextureView> acquired_view{current};
    if(!state_->color_transfer.Copy(source,current,state_->spatial_aa))return false;
    // Read back the exact resolved EoR source (not an invented screenshot)
    // only in explicit cloud QA. Skip an aliased swapchain texture.
    std::vector<std::byte> evidence;
    if(current && source->GetTexture()!=current->GetTexture() && state_->capture.Due())
      evidence=state_->capture.Read(state_->device,state_->context,source->GetTexture());
    // A resize/minimize can arrive during Copy or QA readback. Following
    // the recoverable-present principle in Project Vekta patches 2054/2057,
    // skip this frame rather than present an image that was not rendered.
    // In particular, do not call Present() here: it can acquire another
    // RTV and would certify that other image using this frame's evidence.
    RECT after{};
    if(IsIconic(state_->hwnd) || !GetClientRect(state_->hwnd,&after) ||
       after.right-after.left!=rect.right-rect.left ||
       after.bottom-after.top!=rect.bottom-rect.top)return false;
    if(state_->swapchain->GetCurrentBackBufferRTV()!=acquired_view.RawPtr())return false;
    const auto& final_desc=state_->swapchain->GetDesc();
    if(final_desc.Width!=static_cast<Diligent::Uint32>(after.right-after.left) ||
       final_desc.Height!=static_cast<Diligent::Uint32>(after.bottom-after.top))return false;
    // Diligent may recreate the swapchain INSIDE Present (including a
    // VSync change). Do not retain an external image view across that call:
    // its release path must destroy every old swapchain image view first.
    acquired_view.Release();
    state_->swapchain->Present(vsync?1u:0u);
#ifdef HULK_DILIGENT_PRESENT_RESULT
    const auto result=state_->vulkan_swapchain->GetLastPresentResult();
    if(result!=VK_SUCCESS && result!=VK_SUBOPTIMAL_KHR)return false;
#endif
    state_->capture.Save(evidence);
    return true;
  } catch (...) {
    // A failed GPU copy is NOT permission to present an older guest frame.
    return false;
  }
}
void EorWin32VulkanHost::Shutdown() noexcept {
  if(!state_)return;
  // The native EoR backend can have indexed Draws, resolved images and
  // dynamically mapped constants still pending on the GPU. Wait before
  // destroying the owning VkDevice/VkSwapchain; do not reuse guest fences.
  try {
    if(state_->context)state_->context->Flush();
    if(state_->device)state_->device->IdleGPU();
  } catch (...) {
    // Driver loss still needs the host resources released.
  }
  state_.reset();
}
Diligent::IRenderDevice* EorWin32VulkanHost::Device() const noexcept {
  return state_?state_->device.RawPtr():nullptr;
}
Diligent::IDeviceContext* EorWin32VulkanHost::Context() const noexcept {
  return state_?state_->context.RawPtr():nullptr;
}
Diligent::ISwapChain* EorWin32VulkanHost::SwapChain() const noexcept {
  return state_?state_->swapchain.RawPtr():nullptr;
}
bool EorWin32VulkanHost::CompositeOriginalColor(Diligent::ITextureView* color,
    native::Rect rect,native::Size physical,bool vsync) noexcept {
  if(!color || !color->GetTexture() || !SwapChain())return false;
  const auto& src=color->GetTexture()->GetDesc();
  if(!native::HasFullNativeCompositePixels({src.Width,src.Height},rect,physical))
    return false;
  const auto& dst=SwapChain()->GetDesc();
  return dst.Width==physical.width && dst.Height==physical.height &&
         PresentOriginalColor(color,vsync);
}
NativeWin32EorCompositeOutput BindNativeWin32EorVulkanOutput(
    EorWin32VulkanHost& host,bool vsync) {
  return [&host,vsync](Diligent::ITextureView* color,
                       native::Rect rect,native::Size physical) {
    return host.CompositeOriginalColor(color,rect,physical,vsync);
  };
}
struct NativeWin32EorBackbuffer::State {
  Diligent::ISwapChain* swapchain=nullptr;
  VulkanColorTransfer transfer;
};
NativeWin32EorBackbuffer::NativeWin32EorBackbuffer() noexcept=default;
NativeWin32EorBackbuffer::~NativeWin32EorBackbuffer() noexcept=default;
bool NativeWin32EorBackbuffer::Initialize(Diligent::IRenderDevice* device,
    Diligent::IDeviceContext* context,Diligent::ISwapChain* chain) noexcept {
  if(state_ || !device || !context || !chain)return false;
  try {
    auto next=std::make_unique<State>();
    if(!next->transfer.Initialize(device,context))return false;
    next->swapchain=chain;
    state_=std::move(next);
    return true;
  } catch (...) {return false;}
}
bool NativeWin32EorBackbuffer::Composite(Diligent::ITextureView* color,
    native::Rect rect,native::Size physical) noexcept {
  if(!state_ || !color)return false;
  try {
    auto* texture=color->GetTexture();
    if(!texture)return false;
    const auto& src=texture->GetDesc();
    const auto& dst=state_->swapchain->GetDesc();
    if(dst.Width!=physical.width || dst.Height!=physical.height ||
       !native::HasFullNativeCompositePixels({src.Width,src.Height},rect,physical))
      return false;
    return state_->transfer.Copy(color,state_->swapchain->GetCurrentBackBufferRTV());
  } catch (...) {return false;}
}
} // namespace hulk::eor::gpu
#endif
