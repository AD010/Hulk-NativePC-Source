#include "eor_native_startup.h"
#include "eor_source_pack_paths.h"
#include "eor_win32_vulkan_host.h"
#include <filesystem>
#include <functional>
#include <memory>
#include <utility>

#if !defined(HULK_EOR_ONLY)
#error Independent EoR startup requires the native EoR target
#endif

namespace hulk {
bool StartNativeEorHost(NativeEorStartupServices services,
    const std::filesystem::path& cache,
    const std::filesystem::path& source_root) {
  if(!services.enable_capture || !services.acquire_window ||
     !services.relinquish_previous_graphics || !services.post ||
     !services.register_window || !services.report) return false;
  using namespace eor::xdk;
  if(CompiledSourceCall(0x82880778u)!=OriginalSourceCall::Present ||
     CompiledSourceCall(0x82888C40u)!=OriginalSourceCall::ClearF ||
     CompiledSourceCall(0x8288E318u)!=OriginalSourceCall::DrawIndexedVertices) {
    services.report(true,"[HULK/EOR-WIN32] missing compiled original Draw roles");
    return false;
  }
  const auto root=source_root.empty()?eor::source::ResolvePackRoot(cache,{}):source_root;
  if(!HasVerifiedSourceShaderPack() &&
     !InstallVerifiedSourceShaderPackFromDirectory(root) &&
     !HasVerifiedOriginalShaderCaptureIndex()) {
    services.report(true,"[HULK/EOR-WIN32] startup failed: original shader identity bank unavailable");
    return false;
  }
  services.enable_capture();
  if(!CaptureEnabled()) {
    services.report(true,"[HULK/EOR-WIN32] startup failed: original Draw capture disabled");
    return false;
  }
  InstallOriginalEorMaterialCandidateIndexPath(root/"HEORCND1.bin");
  auto* hwnd=services.acquire_window();
  if(!hwnd) {
    services.report(true,"[HULK/EOR-WIN32] startup failed: native HWND missing");
    return false;
  }
  if(!services.relinquish_previous_graphics()) {
    services.report(true,"[HULK/EOR-WIN32] startup failed: SDK synchronization-only mode rejected");
    return false;
  }
  auto host=std::make_unique<eor::gpu::EorWin32VulkanHost>();
  if(!host->Create(hwnd)) {
    services.report(true,"[HULK/EOR-WIN32] startup failed: independent Vulkan device or swapchain creation");
    return false;
  }
  if(!StartExclusiveEorFrames(std::move(host),std::move(services.post)))return false;
  services.register_window(hwnd);
  services.report(false,"[HULK/EOR-WIN32] independent Vulkan host initialized without NativeX renderer linkage; awaiting original frame");
  return true;
}
} // namespace hulk
