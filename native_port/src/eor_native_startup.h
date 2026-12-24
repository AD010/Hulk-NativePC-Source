#pragma once
// Native startup boundary: no SDK window, PPC context or graphics plugin type.
// The legacy launcher implements the narrow service callbacks until its
// synchronization and application owner are replaced. Native rendering
// owns the same original frame executor and shader/material banks.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace hulk::eor::gpu { class EorWin32VulkanHost; }
namespace hulk::eor::xdk {
enum class OriginalSourceCall : uint8_t {
  None, DrawVertices, DrawIndexedVertices, DrawVerticesUP, EndVertices,
  SetRenderTarget, SetDepthStencilSurface, ClearF, Resolve, BeginTiling,
  EndTiling, Present, KickSegment, NewSegment
};
OriginalSourceCall CompiledSourceCall(uint32_t guest) noexcept;
bool CaptureEnabled();
bool InstallVerifiedSourceShaderPackFromDirectory(
    const std::filesystem::path& user_private_shader_dir) noexcept;
bool HasVerifiedSourceShaderPack() noexcept;
bool HasVerifiedOriginalShaderCaptureIndex() noexcept;
void InstallOriginalEorGameAssetRoot(const std::filesystem::path& user_original_game_root);
bool InstallNativePcPackageRoot(const std::filesystem::path& native_install_root) noexcept;
void InstallOriginalEorMaterialCandidateIndexPath(
    const std::filesystem::path& private_source_index);
// The post callback must enqueue work on the actual window thread.
bool StartExclusiveEorFrames(std::unique_ptr<gpu::EorWin32VulkanHost> host,
    std::function<bool(std::function<void()>)> post,
    std::string* failure_reason=nullptr) noexcept;
void StopExclusiveEorFrames() noexcept;
}

namespace hulk {
struct NativeEorStartupServices {
  std::function<void()> enable_capture;
  std::function<void*()> acquire_window;
  std::function<bool()> relinquish_previous_graphics;
  std::function<bool(std::function<void()>)> post;
  std::function<void(void*)> register_window;
  std::function<void(void*)> unregister_window;
  std::function<void(bool,const char*)> report; // true = error
  // Required rollback when startup enabled capture but could not retain the host.
  std::function<void()> disable_capture;
};
bool StartNativeEorHost(NativeEorStartupServices services,
    const std::filesystem::path& cache,
    const std::filesystem::path& source_root);
}
