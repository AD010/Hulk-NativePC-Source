// Run the actual native startup orchestration without SDK, GPU or game files.
// The fake host only tests ownership, lifetime and failure sequencing.
#include "../native_port/src/eor_native_startup.h"
#include "../native_port/src/eor_win32_vulkan_host.h"
#include <cstdlib>
#include <utility>
#include <vector>

namespace {
void Check(bool ok) { if(!ok)std::abort(); }
enum Step { Roles, Pack, Load, Identity, Enable, Capture, Material, Window,
            Relinquish, Create, Start, Post, Register, Error, Ready };
std::vector<Step> steps;
bool roles_ok=true,pack_ok=true,load_ok=true,identity_ok=true,capture_ok=true;
bool window_ok=true,relinquish_ok=true,create_ok=true,start_ok=true;
int window_token=0;
void Reset() {
  steps.clear();
  roles_ok=pack_ok=load_ok=identity_ok=capture_ok=window_ok=
      relinquish_ok=create_ok=start_ok=true;
}
hulk::NativeEorStartupServices Services() {
  return {[]{steps.push_back(Enable);},
          []()->void* {steps.push_back(Window);return window_ok?&window_token:nullptr;},
          []{steps.push_back(Relinquish);return relinquish_ok;},
          [](std::function<void()> task){steps.push_back(Post);task();return true;},
          [](void* handle){Check(handle==&window_token);steps.push_back(Register);},
          [](bool error,const char*){steps.push_back(error?Error:Ready);}};
}
bool Run() {return hulk::StartNativeEorHost(Services(),{},"source");}
}
namespace hulk::eor::xdk {
OriginalSourceCall CompiledSourceCall(uint32_t guest) noexcept {
  steps.push_back(Roles);
  if(!roles_ok)return OriginalSourceCall::None;
  if(guest==0x82880778u)return OriginalSourceCall::Present;
  if(guest==0x82888C40u)return OriginalSourceCall::ClearF;
  if(guest==0x8288E318u)return OriginalSourceCall::DrawIndexedVertices;
  return OriginalSourceCall::None;
}
bool HasVerifiedSourceShaderPack() noexcept {steps.push_back(Pack);return pack_ok;}
bool InstallVerifiedSourceShaderPackFromDirectory(const std::filesystem::path& root) noexcept {
  Check(root=="source");steps.push_back(Load);return load_ok;
}
bool HasVerifiedOriginalShaderCaptureIndex() noexcept {steps.push_back(Identity);return identity_ok;}
bool CaptureEnabled() {steps.push_back(Capture);return capture_ok;}
void InstallOriginalEorMaterialCandidateIndexPath(const std::filesystem::path& path) {
  Check(path==std::filesystem::path("source")/"HEORCND1.bin");steps.push_back(Material);
}
bool StartExclusiveEorFrames(std::unique_ptr<gpu::EorWin32VulkanHost> host,
    std::function<bool(std::function<void()>)> post) noexcept {
  Check(bool(host));steps.push_back(Start);
  return start_ok && post([]{});
}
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
  Check(steps==std::vector<Step>{Roles,Roles,Roles,Pack,Enable,Capture,Material,
                                Window,Relinquish,Create,Start,Post,Register,Ready});
  Reset();roles_ok=false;Check(!Run());Check(steps==std::vector<Step>{Roles,Error});
  Reset();pack_ok=load_ok=identity_ok=false;Check(!Run());
  Check(steps==std::vector<Step>{Roles,Roles,Roles,Pack,Load,Identity,Error});
  Reset();capture_ok=false;Check(!Run());Check(steps.back()==Error && steps[5]==Capture);
  Reset();window_ok=false;Check(!Run());Check(steps.back()==Error && steps[7]==Window);
  Reset();relinquish_ok=false;Check(!Run());Check(steps.back()==Error && steps[8]==Relinquish);
  Reset();create_ok=false;Check(!Run());Check(steps.back()==Error && steps[9]==Create);
  Reset();start_ok=false;Check(!Run());Check(steps.back()==Start);
  Reset();pack_ok=load_ok=false;Check(Run());Check(steps[5]==Identity);
  Reset();auto missing=Services();missing.post={};
  Check(!hulk::StartNativeEorHost(std::move(missing),{},"source"));Check(steps.empty());
}
