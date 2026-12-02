#include "eor_xdk_hook_bridge.h"
#include "eor_source_pack_paths.h"
#include "eor_win32_vulkan_host.h"
#include <rex/logging.h>
#include <rex/cvar.h>
#include <rex/ui/window.h>
#include <rex/ui/windowed_app_context.h>
#include <rex/system/interfaces/graphics.h>
#include <filesystem>
#include <functional>
#include <memory>
#include <utility>

#if !defined(_WIN32) || !defined(HULK_EOR_ONLY)
#error Independent EoR startup must be built only for the Windows EoR target
#endif

REXCVAR_DEFINE_BOOL(hulk_eor_exclusive_vulkan,false,"Hulk/Graphics",
                    "Start with the independent Win32 EoR Vulkan presenter (requires restart)");
REXCVAR_DEFINE_INT32(hulk_guest_swap_fps_cap, 0, "Hulk/Performance",
                     "Maximum XDK VdSwap rate, 0 means no additional pacing");

namespace hulk {
void GameWindowRegisterNativeWindow(void* handle) noexcept;
// The SDK still provides the original PPC/XDK synchronization ABI, but
// the game never instantiates a NativeX profile, device, worker or callback.
bool EorInitialize(rex::system::IGraphicsSystem* graphics,
    rex::ui::Window* window,const std::filesystem::path& cache,
    const std::filesystem::path& source_root) {
  if(!graphics || !window || graphics->has_presentation() || graphics->presenter() ||
     graphics->provider()) {
    REXLOG_ERROR("[HULK/EOR-WIN32] independent host requires provider-free guest sync and sole presentation ownership");
    return false;
  }
  using namespace eor::xdk;
  if(CompiledSourceCall(0x82880778u)!=OriginalSourceCall::Present ||
     CompiledSourceCall(0x82888C40u)!=OriginalSourceCall::ClearF ||
     CompiledSourceCall(0x8288E318u)!=OriginalSourceCall::DrawIndexedVertices) {
    REXLOG_ERROR("[HULK/EOR-WIN32] missing compiled original Draw roles");
    return false;
  }
  const auto root=source_root.empty()?eor::source::ResolvePackRoot(cache,{}):source_root;
  if(!HasVerifiedSourceShaderPack() &&
     !InstallVerifiedSourceShaderPackFromDirectory(root) &&
     !HasVerifiedOriginalShaderCaptureIndex()) {
    REXLOG_ERROR("[HULK/EOR-WIN32] startup failed: original shader identity bank unavailable");
    return false;
  }
  rex::cvar::SetFlagByName("hulk_eor_xdk_capture","true");
  if(!CaptureEnabled()) {
    REXLOG_ERROR("[HULK/EOR-WIN32] startup failed: original Draw capture disabled");
    return false;
  }
  InstallOriginalEorMaterialCandidateIndexPath(root/"HEORCND1.bin");
  auto* hwnd=window->GetNativeWindowHandle();
  if(!hwnd) {
    REXLOG_ERROR("[HULK/EOR-WIN32] startup failed: native HWND missing");
    return false;
  }
  if(!graphics->SetHostRendering(false)) {
    REXLOG_ERROR("[HULK/EOR-WIN32] startup failed: SDK synchronization-only mode rejected");
    return false;
  }
  auto host=std::make_unique<eor::gpu::EorWin32VulkanHost>();
  if(!host->Create(hwnd)) {
    REXLOG_ERROR("[HULK/EOR-WIN32] startup failed: independent Vulkan device or swapchain creation");
    return false;
  }
  auto& ui=window->app_context();
  if(!StartExclusiveEorFrames(std::move(host),[&ui](std::function<void()> task) {
       return ui.CallInUIThreadDeferred(std::move(task));
     }))return false;
  GameWindowRegisterNativeWindow(hwnd);
  REXLOG_INFO("[HULK/EOR-WIN32] independent Vulkan host initialized without NativeX renderer linkage; awaiting original frame");
  return true;
}
} // namespace hulk
