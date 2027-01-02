// Run the actual native startup orchestration without SDK, GPU or game files.
// The fake host only tests ownership, lifetime and failure sequencing.
#include "../native_port/src/eor_native_startup.h"
#include "../native_port/src/eor_win32_vulkan_host.h"
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <utility>
#include <vector>

namespace {
// Variadic so commas in braced initializer lists remain part of one assertion.
#define Check(...) do { if(!(__VA_ARGS__)) { \
  std::fprintf(stderr,"[HULK/STARTUP-TEST] %s:%d: %s\n",__FILE__,__LINE__,#__VA_ARGS__); \
  std::fflush(stderr); std::abort(); \
} } while(false)
enum Step { Roles, Pack, Load, Identity, Enable, Disable, Capture, Material, Window,
            Relinquish, Create, Start, Post, Stop, Register, Unregister, Error, Ready };
std::vector<Step> steps;
bool roles_ok=true,pack_ok=true,load_ok=true,identity_ok=true,capture_ok=true;
uint32_t missing_role=0;
bool capture_was_enabled=false,enable_throws=false,register_ok=true;
unsigned capture_checks=0;
bool window_ok=true,relinquish_ok=true,relinquish_throws=false,create_ok=true,start_ok=true;
int window_token=0;
void Reset() {
  steps.clear();
  roles_ok=pack_ok=load_ok=identity_ok=capture_ok=window_ok=
      relinquish_ok=create_ok=start_ok=true;
  missing_role=0;
  capture_was_enabled=false;enable_throws=false;register_ok=true;relinquish_throws=false;capture_checks=0;
}
hulk::NativeEorStartupServices Services() {
  return {[ ]{steps.push_back(Enable);if(enable_throws)throw 1;},
          []()->void* {steps.push_back(Window);return window_ok?&window_token:nullptr;},
          []{steps.push_back(Relinquish);if(relinquish_throws)throw 1;return relinquish_ok;},
          [](std::function<void()> task){steps.push_back(Post);task();return true;},
          [](void* handle){Check(handle==&window_token);steps.push_back(Register);if(!register_ok)throw 1;},
          [](void* handle){Check(handle==&window_token);steps.push_back(Unregister);},
          [](bool error,const char*){steps.push_back(error?Error:Ready);},
          []{steps.push_back(Disable);}};
}
bool Run() {return hulk::StartNativeEorHost(Services(),{},"source");}
}
namespace hulk::eor::xdk {
OriginalSourceCall CompiledSourceCall(uint32_t guest) noexcept {
  steps.push_back(Roles);
  if(!roles_ok || guest==missing_role)return OriginalSourceCall::None;
  switch(guest) {
    case 0x8288DF30u:return OriginalSourceCall::DrawVertices;
    case 0x8288E318u:return OriginalSourceCall::DrawIndexedVertices;
    case 0x8288DE90u:return OriginalSourceCall::DrawIndexedVerticesUP;
    case 0x8288D908u:return OriginalSourceCall::DrawVerticesUP;
    case 0x8288D8F8u:return OriginalSourceCall::EndVertices;
    case 0x8287F2C0u:return OriginalSourceCall::SetRenderTarget;
    case 0x8287F628u:return OriginalSourceCall::SetDepthStencilSurface;
    case 0x82888C40u:return OriginalSourceCall::ClearF;
    case 0x828897F8u:return OriginalSourceCall::Resolve;
    case 0x8288A900u:return OriginalSourceCall::BeginTiling;
    case 0x8288AD98u:return OriginalSourceCall::EndTiling;
    case 0x82880778u:return OriginalSourceCall::Present;
    default:return OriginalSourceCall::None;
  }
}
bool HasVerifiedSourceShaderPack() noexcept {steps.push_back(Pack);return pack_ok;}
bool InstallVerifiedSourceShaderPackFromDirectory(const std::filesystem::path& root) noexcept {
  Check(root=="source");steps.push_back(Load);return load_ok;
}
bool HasVerifiedOriginalShaderCaptureIndex() noexcept {steps.push_back(Identity);return identity_ok;}
bool CaptureEnabled() {
  steps.push_back(Capture);
  return capture_checks++==0u?capture_was_enabled:capture_ok;
}
void InstallOriginalEorMaterialCandidateIndexPath(const std::filesystem::path& path) {
  Check(path==std::filesystem::path("source")/"HEORCND1.bin");steps.push_back(Material);
}
bool StartExclusiveEorFrames(std::unique_ptr<gpu::EorWin32VulkanHost> host,
    std::function<bool(std::function<void()>)> post,std::string* failure_reason) noexcept {
  Check(bool(host));steps.push_back(Start);
  if(!start_ok) {
    if(failure_reason)*failure_reason="test exclusive EoR session rejection";
    return false;
  }
  return post([]{});
}
void StopExclusiveEorFrames() noexcept { steps.push_back(Stop); }
}
namespace hulk::eor::gpu {
struct EorWin32VulkanHost::State {};
EorWin32VulkanHost::EorWin32VulkanHost() noexcept=default;
EorWin32VulkanHost::~EorWin32VulkanHost() noexcept=default;
bool EorWin32VulkanHost::Create(void* handle) noexcept {
  Check(handle==&window_token);steps.push_back(::Create);return create_ok;
}
}
int main() {
  Reset();Check(Run());
  std::vector<Step> expected(12u,Roles);
  expected.insert(expected.end(),{Pack,Material,Window,Create,Start,Post,
      Capture,Enable,Capture,Register,Relinquish,Ready});
  Check(steps==expected);
  // UP geometry has its own pinned USA entry; a missing route must reject
  // takeover before the Vulkan host displaces the original presenter.
  Reset();missing_role=0x8288DE90u;Check(!Run());
  Check(steps==std::vector<Step>{Roles,Roles,Roles,Error});
  Reset();roles_ok=false;Check(!Run());Check(steps==std::vector<Step>{Roles,Error});
  Reset();pack_ok=load_ok=identity_ok=false;Check(!Run());
  std::vector<Step> missing_shader_steps(12u,Roles);
  missing_shader_steps.insert(missing_shader_steps.end(),{Pack,Load,Identity,Error});
  Check(steps==missing_shader_steps);
  Reset();capture_ok=false;Check(!Run());
  std::vector<Step> failed_capture_steps(12u,Roles);
  failed_capture_steps.insert(failed_capture_steps.end(),{Pack,Material,Window,
      Create,Start,Post,Capture,Enable,Capture,Stop,Disable,Error});
  Check(steps==failed_capture_steps);
  Reset();capture_was_enabled=true;capture_ok=false;Check(!Run());
  Check(steps[steps.size()-2]==Stop && steps.back()==Error);
  Check(std::find(steps.begin(),steps.end(),Disable)==steps.end());
  Reset();enable_throws=true;Check(!Run());
  Check(steps[steps.size()-3]==Stop && steps[steps.size()-2]==Disable && steps.back()==Error);
  Reset();register_ok=false;Check(!Run());
  Check(steps[steps.size()-4]==Stop && steps[steps.size()-3]==Unregister &&
        steps[steps.size()-2]==Disable && steps.back()==Error);
  Check(std::find(steps.begin(),steps.end(),Relinquish)==steps.end());
  Reset();window_ok=false;Check(!Run());Check(steps.back()==Error && std::find(steps.begin(),steps.end(),Window)!=steps.end());
  Check(std::find(steps.begin(),steps.end(),Enable)==steps.end());
  Reset();relinquish_ok=false;Check(!Run());
  Check(steps[steps.size()-4]==Stop && steps[steps.size()-3]==Unregister &&
        steps[steps.size()-2]==Disable && steps.back()==Error);
  Check(std::find(steps.begin(),steps.end(),Enable)!=steps.end());
  Reset();relinquish_throws=true;Check(!Run());
  Check(steps[steps.size()-4]==Stop && steps[steps.size()-3]==Unregister &&
        steps[steps.size()-2]==Disable && steps.back()==Error);
  Reset();create_ok=false;Check(!Run());Check(steps.back()==Error && std::find(steps.begin(),steps.end(),Create)!=steps.end());
  Check(std::find(steps.begin(),steps.end(),Enable)==steps.end());
  Reset();start_ok=false;Check(!Run());
  Check(steps[steps.size()-2]==Start && steps.back()==Error);
  Check(std::find(steps.begin(),steps.end(),Enable)==steps.end());
  Reset();pack_ok=load_ok=false;Check(Run());
  Check(std::find(steps.begin(),steps.end(),Identity)!=steps.end());
  Reset();auto missing=Services();missing.post={};
  Check(!hulk::StartNativeEorHost(std::move(missing),{},"source"));Check(steps==std::vector<Step>{Error});
  Reset();auto no_rollback=Services();no_rollback.disable_capture={};
  Check(!hulk::StartNativeEorHost(std::move(no_rollback),{},"source"));Check(steps==std::vector<Step>{Error});
  Reset();auto no_unregister=Services();no_unregister.unregister_window={};
  Check(!hulk::StartNativeEorHost(std::move(no_unregister),{},"source"));Check(steps==std::vector<Step>{Error});
}
