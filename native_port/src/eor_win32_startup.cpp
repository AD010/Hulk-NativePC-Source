#include "eor_native_startup.h"
#include "eor_source_pack_paths.h"
#include "eor_win32_vulkan_host.h"
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#if !defined(HULK_EOR_ONLY)
#error Independent EoR startup requires the native EoR target
#endif

namespace hulk {
bool StartNativeEorHost(NativeEorStartupServices services,
    const std::filesystem::path& cache,
    const std::filesystem::path& source_root) {
  if(!services.enable_capture || !services.disable_capture || !services.acquire_window ||
     !services.relinquish_previous_graphics || !services.post ||
     !services.register_window || !services.unregister_window || !services.report) {
    if(services.report)services.report(true,"[HULK/EOR-WIN32] startup failed: native EoR host service table is incomplete");
    return false;
  }
  using namespace eor::xdk;
  // Do not take the window from the guest renderer unless every original
  // geometry and target-timeline entry needed by EoR replay is connected.
  // UP geometry is a distinct USA function (8288DE90), not an indexed Draw alias.
  if(CompiledSourceCall(0x8288DF30u)!=OriginalSourceCall::DrawVertices ||
     CompiledSourceCall(0x8288E318u)!=OriginalSourceCall::DrawIndexedVertices ||
     CompiledSourceCall(0x8288DE90u)!=OriginalSourceCall::DrawIndexedVerticesUP ||
     CompiledSourceCall(0x8288D908u)!=OriginalSourceCall::DrawVerticesUP ||
     CompiledSourceCall(0x8288D8F8u)!=OriginalSourceCall::EndVertices ||
     CompiledSourceCall(0x8287F2C0u)!=OriginalSourceCall::SetRenderTarget ||
     CompiledSourceCall(0x8287F628u)!=OriginalSourceCall::SetDepthStencilSurface ||
     CompiledSourceCall(0x82888C40u)!=OriginalSourceCall::ClearF ||
     CompiledSourceCall(0x828897F8u)!=OriginalSourceCall::Resolve ||
     CompiledSourceCall(0x8288A900u)!=OriginalSourceCall::BeginTiling ||
     CompiledSourceCall(0x8288AD98u)!=OriginalSourceCall::EndTiling ||
     CompiledSourceCall(0x82880778u)!=OriginalSourceCall::Present) {
    services.report(true,"[HULK/EOR-WIN32] missing original Draw/UP/target/Resolve/Tiling capture role");
    return false;
  }
  const auto root=source_root.empty()?eor::source::ResolvePackRoot(cache,{}):source_root;
  if(!HasVerifiedSourceShaderPack() &&
     !InstallVerifiedSourceShaderPackFromDirectory(root) &&
     !HasVerifiedOriginalShaderCaptureIndex()) {
    services.report(true,"[HULK/EOR-WIN32] startup failed: original shader identity bank unavailable");
    return false;
  }
  InstallOriginalEorMaterialCandidateIndexPath(root/"HEORCND1.bin");
  auto* hwnd=services.acquire_window();
  if(!hwnd) {
    services.report(true,"[HULK/EOR-WIN32] startup failed: native HWND missing");
    return false;
  }
  auto host=std::make_unique<eor::gpu::EorWin32VulkanHost>();
  if(!host->Create(hwnd)) {
    const std::string reason=host->FailureReason();
    const std::string message="[HULK/EOR-WIN32] startup failed: "+
        (reason.empty()?std::string("independent Vulkan host creation failed without a diagnostic"):
                        reason);
    services.report(true,message.c_str());
    return false; // previous presenter still owns the window
  }
  std::string session_failure;
  if(!StartExclusiveEorFrames(std::move(host),std::move(services.post),&session_failure)) {
    const std::string message="[HULK/EOR-WIN32] startup failed: "+
        (session_failure.empty()?std::string("exclusive original EoR frame session rejected"):
                                 session_failure);
    services.report(true,message.c_str());
    return false;
  }
  // Do not enable per-call guest capture until the native Vulkan session owns
  // the window. A failed HWND/provider/swapchain/session setup must leave the
  // previous guest presenter untouched and must not leak capture overhead.
  const bool capture_was_enabled=CaptureEnabled();
  const auto rollback_capture=[&]() noexcept {
    if(!capture_was_enabled)try {services.disable_capture();} catch(...) {}
  };
  bool window_registration_attempted=false;
  const auto rollback_host=[&]() noexcept {
    StopExclusiveEorFrames();
    if(window_registration_attempted)try {services.unregister_window(hwnd);} catch(...) {}
    rollback_capture();
  };
  try {
    services.enable_capture();
  } catch(...) {
    StopExclusiveEorFrames();
    rollback_capture();
    services.report(true,"[HULK/EOR-WIN32] startup failed: original Draw capture activation threw");
    return false;
  }
  if(!CaptureEnabled()) {
    StopExclusiveEorFrames();
    rollback_capture();
    services.report(true,"[HULK/EOR-WIN32] startup failed: original Draw capture disabled");
    return false;
  }
  window_registration_attempted=true;
  try {
    services.register_window(hwnd);
  } catch(...) {
    rollback_host();
    services.report(true,"[HULK/EOR-WIN32] startup failed: native window registration threw");
    return false;
  }
  // This is the commit point of the handoff: until it succeeds the previous
  // presenter remains active, so every earlier failure can retire the new
  // Vulkan session and restore the prior capture state without a black window.
  bool relinquished=false;
  try { relinquished=services.relinquish_previous_graphics(); }
  catch(...) { relinquished=false; }
  if(!relinquished) {
    rollback_host();
    services.report(true,"[HULK/EOR-WIN32] startup failed: SDK synchronization-only mode rejected");
    return false;
  }
  services.report(false,"[HULK/EOR-WIN32] independent Vulkan host initialized without NativeX renderer linkage; awaiting original frame");
  return true;
}
} // namespace hulk
