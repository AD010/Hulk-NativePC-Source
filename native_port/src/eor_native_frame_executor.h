#pragma once
#include <optional>
// Execute a complete source-verified original EoR frame on an exclusively
// owned native Win32 Vulkan device/swapchain. No XEX, ReXGlue, NativeX, Xenos
// register interpreter, EDRAM or guest presentation is required by this API.
// The caller supplies authentic frame provenance and source-owned materials.
#include "eor_aot_draw_bridge.h"
#include "eor_win32_vulkan_host.h"
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace hulk::eor::gpu {
class DiligentEorDirectBackend;
class NativeSegmentSync;
struct OriginalFullColorOverwrites;
enum class NativeFrameSubmission : uint8_t {
  IncompleteSource, Submitted, FailedAfterGpu
};
enum class NativePrefixSubmission : uint8_t { IncompleteSource, Recorded, FailedAfterGpu };
struct NativeFrameExecutorTiming {
  double gpu_wait_ms=0.0;
  double segment_wait_ms=0.0;
  double gpu_flush_ms=0.0;
  double replay_record_ms=0.0;
  uint32_t gpu_wait_calls=0;
  uint32_t segment_wait_calls=0;
  uint32_t gpu_flush_calls=0;
};
class EorNativeFrameExecutor final {
 public:
  EorNativeFrameExecutor(
      EorWin32VulkanHost& host,DiligentEorDirectBackend& backend,
      const aot::ShaderBank& shader_bank,const aot::EffectCatalog& effects,
      const aot::ReflectionBank& reflection,
      std::shared_ptr<NativeSegmentSync>* persistent_sync=nullptr) noexcept;
  // Transitional game worker: borrow its existing native Vulkan handles.
  // That worker retains exclusive resize/physical Present ownership.
  // Handles and backend must outlive this executor and remain unchanged.
  EorNativeFrameExecutor(
      Diligent::IRenderDevice* device,Diligent::IDeviceContext* context,
      Diligent::ISwapChain* swapchain,DiligentEorDirectBackend& backend,
      const aot::ShaderBank& shader_bank,const aot::EffectCatalog& effects,
      const aot::ReflectionBank& reflection,
      std::shared_ptr<NativeSegmentSync>* persistent_sync=nullptr) noexcept;
  ~EorNativeFrameExecutor() noexcept;
  EorNativeFrameExecutor(const EorNativeFrameExecutor&)=delete;
  EorNativeFrameExecutor& operator=(const EorNativeFrameExecutor&)=delete;

  // Original Draw/material/mesh sources must already have been verified
  // against the same immutable EoR XDK frame. An empty, partial or letter-
  // boxed frame is not an independent PC-native render. The optional
  // retained owners keep resident geometry/texture buffers alive until the
  // actual Vulkan GPU fence, even during large city destructions.
  NativeFrameSubmission Submit(
      const native::FrameGeometry& physical_frame,
      std::span<const aot::BoundIndexedDraw> ordered_draws,
      const xdk::Frame& source,
      std::vector<std::shared_ptr<const void>> retained_owners={}) noexcept;

  // Record and flush only the new Draws of an independently admitted
  // cumulative source prefix. No physical Present occurs here.
  NativePrefixSubmission AppendLivePrefix(const native::FrameGeometry& frame,
      std::span<const aot::BoundIndexedDraw> new_draws,const xdk::Frame& prefix,
      std::vector<std::shared_ptr<const void>> retained={}) noexcept;
  bool SubmitLiveCheckpoints(uint64_t frame,std::span<const NativeSegmentBoundary> marks) noexcept;
  NativeFrameSubmission FinishLive(const xdk::Frame& source,
      const OriginalFullColorOverwrites& overwrites) noexcept;
  bool AbortLive() noexcept;
  uint64_t LiveFrame() const noexcept;
  size_t LiveRecordedCommands() const noexcept;
  size_t LiveRecordedDraws() const noexcept;
  bool CompletionFailed() const noexcept;
  NativeFrameExecutorTiming LastTiming() const noexcept;

  // Poll on the same native Vulkan render thread as Submit; never retire
  // transient font/debris buffers just because the source frame advanced.
  // Valid until the next Submit or Shutdown; render thread only.
  const char* LastFailure() const noexcept;
  // True only for the last successful actual GPU segmented replay.
  // This diagnostic does not claim a pre-Present source submission.
  bool LastUsedOpenReplay() const noexcept;
  // Host completion of an exact source-labelled native prefix, not guest writeback.
  std::optional<bool> CompletedSourceSegment(uint64_t frame,uint32_t device,uint32_t ticket) noexcept;
  // Render owner only. Both original writeback words are metadata until
  // the guest wait/callback owner has been independently migrated.
  std::optional<NativeSegmentBoundary> CompletedSourceWriteback(
      uint64_t frame,uint32_t device,uint32_t ticket) noexcept;
  // Optional observer on the native render owner, after a real flushed fence.
  // A diagnostic callback must not reenter the executor or deliver guest IRQs.
  using SourceCompletionObserver=void (*)(const NativeSegmentCompletion::Record&,uint64_t) noexcept;
  void SetSourceCompletionObserver(SourceCompletionObserver observer) noexcept;
  bool HasPendingSourceCompletion() const noexcept;
  void RetireCompleted() noexcept;
  void Shutdown() noexcept;
 private:
  struct State;
  std::unique_ptr<State> state_;
};
} // namespace hulk::eor::gpu
