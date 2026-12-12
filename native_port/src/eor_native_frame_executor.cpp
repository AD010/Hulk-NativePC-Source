#include "eor_native_frame_executor.h"
#include "eor_diligent_aot_backend.h"
#include "DeviceContext.h"
#include "RenderDevice.h"
#include "SwapChain.h"
#include "Fence.h"
#include "RefCntAutoPtr.hpp"
#include "eor_native_gpu_completion_queue.h"
#include "eor_native_fence_poll.h"
#include <chrono>
#include <thread>
#include <array>
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <exception>
#include <stdexcept>
#include <utility>

namespace hulk::eor::gpu {
namespace {
// Limit host-side polling, not the duration of a driver API call itself.
// No guest ticket or CPU-side Wait() result is used as completion proof.
template<class Observe>
bool WaitForNativeFence(Observe&& observe) {
  using namespace std::chrono;
  const auto deadline=steady_clock::now()+seconds(5);
  return WaitForObservedNativeFence(observe,[&] {
    if(steady_clock::now()>=deadline)return false;
    std::this_thread::sleep_for(milliseconds(1));return true;
  });
}
class AccumulateMilliseconds final {
 public:
  explicit AccumulateMilliseconds(double& total) noexcept
      :total_(total),start_(std::chrono::steady_clock::now()) {}
  ~AccumulateMilliseconds() noexcept {
    total_+=std::chrono::duration<double,std::milli>(
        std::chrono::steady_clock::now()-start_).count();
  }
 private:
  double& total_;
  std::chrono::steady_clock::time_point start_;
};
}
// The actual fence and its issued values survive target graph recreation.
// Access is restricted to the existing sole Vulkan render owner.
class NativeSegmentSync final : public NativeSegmentSyncGeneration<Diligent::IRenderDevice,
    Diligent::IDeviceContext,Diligent::RefCntAutoPtr<Diligent::IFence>> {
  using Base=NativeSegmentSyncGeneration<Diligent::IRenderDevice,
      Diligent::IDeviceContext,Diligent::RefCntAutoPtr<Diligent::IFence>>;
 public:
  NativeSegmentSync(Diligent::IRenderDevice* device,Diligent::IDeviceContext* context)
      :Base(device,context,&g_original_segment_authority) {}
};
struct EorNativeFrameExecutor::State {
  EorWin32VulkanHost* host=nullptr;
  Diligent::IRenderDevice* device=nullptr;
  Diligent::IDeviceContext* context=nullptr;
  Diligent::ISwapChain* swapchain=nullptr;
  DiligentEorDirectBackend* backend=nullptr;
  const aot::ShaderBank* shaders=nullptr;
  const aot::EffectCatalog* effects=nullptr;
  const aot::ReflectionBank* reflection=nullptr;
  const std::shared_ptr<NativeSegmentSync> segment_sync;
  Diligent::RefCntAutoPtr<Diligent::IFence> fence;
  Diligent::RefCntAutoPtr<Diligent::IFence>& segment_fence;
  NativeSegmentCompletion& segment_completion;
  explicit State(std::shared_ptr<NativeSegmentSync> sync)
      :segment_sync(std::move(sync)),segment_fence(segment_sync->fence),
       segment_completion(segment_sync->completion) {}
  EorNativeFrameExecutor::SourceCompletionObserver source_observer=nullptr;
  uint64_t last_submitted_frame=0;
  bool completion_failed=false;
  bool last_used_open_replay=false;
  std::array<char,768> failure{};
  void SetFailure(const char* message) noexcept {
    const auto n=(std::min)(std::strlen(message),failure.size()-1);
    std::memcpy(failure.data(),message,n);failure[n]=0;
  }
  NativeGpuCompletionQueue pending;
  NativeFrameExecutorTiming timing{};
  void FlushMeasured() {
    ++timing.gpu_flush_calls;
    AccumulateMilliseconds elapsed(timing.gpu_flush_ms);
    context->Flush();
  }
  std::unique_ptr<aot::OriginalOpenAotRecorder> live;
  uint64_t live_sequence=0;
  uint32_t live_device=0;
  size_t live_commands=0,live_draws=0;
  bool live_began_gpu=false;
  size_t live_checkpoint_count=0;
  void ResetLive() noexcept {
    live.reset();live_sequence=0;live_device=0;live_commands=live_draws=0;
    live_began_gpu=false;live_checkpoint_count=0;
  }
  bool PollSegmentFence() noexcept {
    if(!segment_fence || !segment_sync->HasSourceAuthority())return false;
    try {
      const auto previous=segment_completion.LastCompleted();
      if(!segment_sync->Observe(segment_fence->GetCompletedValue()))return false;
      if(source_observer)segment_completion.VisitCompletedAfter(previous,source_observer);
      return true;
    } catch(...) {segment_sync->FailSourceFence();return false;}
  }
  void FailResourceCompletion() noexcept {
    completion_failed=true;
    segment_sync->FailSourceFence();
  }
  bool PollFrameFence() noexcept {
    if(completion_failed || !fence)return false;
    try {
      const auto done=fence->GetCompletedValue();
      if(!pending.AcceptsObservation(done)) {
        FailResourceCompletion();return false;
      }
      const auto last=pending.RetireThrough(done);
      if(last)backend->RetireCompletedOriginalFontDraws(last);
      return true;
    } catch(...) {FailResourceCompletion();return false;}
  }
  // Only call with the scene closed. Full-queue pressure must not use
  // Diligent's unchecked WaitForIdle or its emulated fence Wait(): the
  // pinned Vulkan backend can advance a fence even after a failed wait.
  bool WaitForOwners(bool all) noexcept {
    ++timing.gpu_wait_calls;
    AccumulateMilliseconds elapsed(timing.gpu_wait_ms);
    bool complete=false;
    try {
      complete=WaitForNativeFence([&]()->std::optional<bool> {
        if(!PollFrameFence())return {};
        return all?pending.Empty():!pending.Full();
      });
    } catch(...) {}
    if(complete)return true;
    FailResourceCompletion();return false;
  }
  bool CompletePending() noexcept {
    if(pending.Empty())return true;
    if(completion_failed || !context || !fence)return false;
    try {
      // Aborted partially recorded scenes can have a reservation without
      // a fence. Append one exact host signal AFTER aborting the scene.
      if(!pending.BackSignal()) {
        const auto signal=pending.NextSignal();
        if(!signal) {FailResourceCompletion();return false;}
        context->EnqueueSignal(fence,signal);
        if(!pending.CommitFence(signal)) {FailResourceCompletion();return false;}
      }
      FlushMeasured();
      return WaitForOwners(true);
    } catch(...) {FailResourceCompletion();return false;}
  }
  bool CanSignalLiveMarks(std::span<const NativeSegmentBoundary> marks,size_t covered) {
    if(marks.empty() || marks.size()>NativeSegmentCompletion::Capacity-live_checkpoint_count ||
       !ValidNativeSegmentBoundaries(marks,covered,live_device) || !PollSegmentFence())return false;
    return segment_completion.CanRecordBatch(live_sequence,marks);
  }
  // A terminal or sealed replay batch cannot be retried by the live
  // timer. Preserve its labels by waiting only for the oldest already
  // flushed native signal that frees enough ledger slots. Never wait
  // on an original ticket, an unflushed signal, or GPU-wide idle.
  bool EnsureSealedCheckpointCapacity(uint64_t frame,
      std::span<const NativeSegmentBoundary> marks) noexcept {
    if(!segment_fence || !segment_sync->HasSourceAuthority() ||
       !PollSegmentFence())return false;
    const auto needed=segment_completion.CompletionNeededForBatch(frame,marks);
    if(!needed)return false;
    if(!*needed)return true;
    if(*needed>segment_sync->flushed_signal || segment_sync->signal_pending)return false;
    ++timing.segment_wait_calls;
    AccumulateMilliseconds elapsed(timing.segment_wait_ms);
    try {
      return WaitForNativeFence([&]()->std::optional<bool> {
        if(!PollSegmentFence())return {};
        return segment_completion.LastCompleted()>=*needed;
      }) && segment_completion.CanRecordBatch(frame,marks);
    } catch(...) {
      segment_sync->FailSourceFence();return false;
    }
  }
  void SignalLiveMarks(std::span<const NativeSegmentBoundary> marks) {
    const auto signal=segment_completion.NextSignal();
    if(!segment_sync->BeginSignal()) {
      if(!segment_sync->HasSourceAuthority())return; // discard labels, not graphics
      throw std::runtime_error("Native segment fence cannot be enqueued twice before Flush");
    }
    context->EnqueueSignal(segment_fence,signal);
    if(!segment_completion.RecordSubmittedBatch(live_sequence,marks,signal))
      throw std::runtime_error("Native live segment fence identity invariant failed");
    live_checkpoint_count+=marks.size();
  }
};
EorNativeFrameExecutor::EorNativeFrameExecutor(
    EorWin32VulkanHost& host,DiligentEorDirectBackend& backend,
    const aot::ShaderBank& shaders,const aot::EffectCatalog& effects,
    const aot::ReflectionBank& reflection,std::shared_ptr<NativeSegmentSync>* persistent_sync) noexcept
    :EorNativeFrameExecutor(host.Device(),host.Context(),host.SwapChain(),
                            backend,shaders,effects,reflection,persistent_sync) {
  if(state_)state_->host=&host;
}
EorNativeFrameExecutor::EorNativeFrameExecutor(
    Diligent::IRenderDevice* device,Diligent::IDeviceContext* context,
    Diligent::ISwapChain* swapchain,DiligentEorDirectBackend& backend,
    const aot::ShaderBank& shaders,const aot::EffectCatalog& effects,
    const aot::ReflectionBank& reflection,std::shared_ptr<NativeSegmentSync>* persistent_sync) noexcept {
  try {
    auto state=std::make_unique<State>(
        AcquireNativeSegmentSyncGeneration(device,context,persistent_sync));
    state->device=device;state->context=context;state->swapchain=swapchain;
    state->backend=&backend;state->shaders=&shaders;
    state->effects=&effects;state->reflection=&reflection;
    if(device && context && swapchain) {
      Diligent::FenceDesc desc{};
      desc.Name="Native EoR original Draw completion";
      desc.Type=Diligent::FENCE_TYPE_CPU_WAIT_ONLY;
      // A failed allocation must reject new GPU work before Draw rather
      // than pretend the void WaitForIdle API proves GPU completion.
      try {device->CreateFence(desc,&state->fence);}
      catch (...) {state->fence.Release();}
      desc.Name="Native EoR verified source segment completion";
      // The ledger belongs to this fence; never reset either on a scene rebind.
      if(!state->segment_fence && !state->segment_sync->failed) {
        try {device->CreateFence(desc,&state->segment_fence);}
        catch (...) {state->segment_fence.Release();}
      }
    }
    state_=std::move(state);
  } catch (...) {
    // No GPU work is admitted until an executor and its resource fence exist.
  }
}
EorNativeFrameExecutor::~EorNativeFrameExecutor() noexcept {Shutdown();}
std::optional<bool> EorNativeFrameExecutor::CompletedSourceSegment(
    uint64_t frame,uint32_t device,uint32_t ticket) noexcept {
  RetireCompleted();
  if(!state_ || !state_->segment_fence || state_->completion_failed)return {};
  return state_->segment_sync->Completed(frame,device,ticket);
}
std::optional<NativeSegmentBoundary> EorNativeFrameExecutor::CompletedSourceWriteback(
    uint64_t frame,uint32_t device,uint32_t ticket) noexcept {
  RetireCompleted();
  if(!state_ || !state_->segment_fence || state_->completion_failed)return {};
  return state_->segment_sync->CompletedWriteback(frame,device,ticket);
}
bool EorNativeFrameExecutor::LastUsedOpenReplay() const noexcept {
  return state_ && state_->last_used_open_replay;
}
const char* EorNativeFrameExecutor::LastFailure() const noexcept {
  return state_?state_->failure.data():"Native frame executor not allocated";
}
void EorNativeFrameExecutor::SetSourceCompletionObserver(SourceCompletionObserver observer) noexcept {
  if(state_)state_->source_observer=observer;
}
bool EorNativeFrameExecutor::HasPendingSourceCompletion() const noexcept {
  return state_ && state_->segment_fence && !state_->completion_failed &&
      state_->segment_sync->NeedsObservation();
}
void EorNativeFrameExecutor::RetireCompleted() noexcept {
  if(!state_ || !state_->backend)return;
  if(state_->completion_failed)return;
  state_->PollSegmentFence();
  // Transient owner retirement requires a closed backend scene.
  if(!state_->fence || state_->live_sequence)return;
  state_->PollFrameFence();
}
uint64_t EorNativeFrameExecutor::LiveFrame() const noexcept {return state_?state_->live_sequence:0;}
size_t EorNativeFrameExecutor::LiveRecordedCommands() const noexcept {return state_?state_->live_commands:0;}
size_t EorNativeFrameExecutor::LiveRecordedDraws() const noexcept {return state_?state_->live_draws:0;}
bool EorNativeFrameExecutor::CompletionFailed() const noexcept {return !state_ || state_->completion_failed;}
NativeFrameExecutorTiming EorNativeFrameExecutor::LastTiming() const noexcept {
  return state_?state_->timing:NativeFrameExecutorTiming{};
}
bool EorNativeFrameExecutor::AbortLive() noexcept {
  if(!state_ || !state_->live_sequence)return !CompletionFailed();
  auto& s=*state_;const auto sequence=s.live_sequence;
  // No sealed source remains to corroborate already submitted live labels.
  // Revoke their authority, not the independent GPU resource retirement.
  if(s.live_checkpoint_count)s.segment_sync->InvalidateSource();
  s.segment_sync->AbortUnflushedSignal();
  s.live.reset();
  if(s.live_began_gpu) {
    s.last_submitted_frame=sequence;
    if(!s.CompletePending())s.FailResourceCompletion();
  } else {
    s.backend->AbortScene();
    if(!s.pending.CancelUnsubmitted(sequence))s.completion_failed=true;
    else s.backend->DiscardUnsubmittedOriginalFontDraws(sequence);
  }
  s.ResetLive();
  if(s.completion_failed)s.segment_sync->FailSourceFence();
  else s.PollSegmentFence();
  return !s.completion_failed;
}
NativePrefixSubmission EorNativeFrameExecutor::AppendLivePrefix(
    const native::FrameGeometry& frame,std::span<const aot::BoundIndexedDraw> draws,
    const xdk::Frame& prefix,std::vector<std::shared_ptr<const void>> retained) noexcept {
  if(!state_ || state_->completion_failed)return NativePrefixSubmission::FailedAfterGpu;
  auto& s=*state_;s.SetFailure("");
  if(!s.live_sequence)s.timing={};
  const auto fail=[&](const char* detail) noexcept {
    s.SetFailure(detail);const bool touched=s.live_began_gpu;
    const bool recovered=AbortLive();
    return touched || !recovered?NativePrefixSubmission::FailedAfterGpu:NativePrefixSubmission::IncompleteSource;
  };
  try {
    if(!s.backend || !s.device || !s.context || !s.swapchain ||
       !s.fence || !s.pending.NextSignal() ||
       (s.host && (s.host->Device()!=s.device || s.host->Context()!=s.context ||
                   s.host->SwapChain()!=s.swapchain)) ||
       !s.backend->UsesNativeHostGpu(s.device,s.context) ||
       !s.shaders || !s.effects || !s.reflection || !prefix.sequence ||
       prefix.sequence<=s.last_submitted_frame || !prefix.native_prefix_epoch ||
       !xdk::ValidateOriginalOpenCommandTimeline(prefix))
      return fail("Invalid independent live source ownership");
    const auto& swap=s.swapchain->GetDesc();
    if(frame.backbuffer.width!=swap.Width || frame.backbuffer.height!=swap.Height)
      return fail("Live native swapchain extent changed");
    if(!s.live_sequence) {
      if(draws.size()!=prefix.calls.size())return fail("Invalid first live Draw range");
      RetireCompleted();
      if(s.completion_failed || (s.pending.Full() && !s.WaitForOwners(false)))
        return fail("Cannot prove completion of previous native GPU owners");
      if(!s.pending.Reserve(prefix.sequence,retained))return fail("Live GPU owner reservation failed");
      s.live_sequence=prefix.sequence;s.live_device=prefix.commands.front().gpr[0];
      s.live_began_gpu=false;s.last_used_open_replay=false;
      s.live=std::make_unique<aot::OriginalOpenAotRecorder>(frame,prefix.sequence,s.live_device,0u,
          prefix.native_prefix_epoch,*s.shaders,*s.effects,*s.reflection,*s.backend,&s.live_began_gpu);
    } else {
      if(prefix.sequence!=s.live_sequence || prefix.commands.size()<=s.live_commands ||
         prefix.calls.size()<s.live_draws || draws.size()!=prefix.calls.size()-s.live_draws ||
         !s.pending.AppendOwners(prefix.sequence,retained))return fail("Noncontiguous live source ownership");
    }
    s.live->Append(prefix,draws);
    s.live_commands=prefix.commands.size();s.live_draws=prefix.calls.size();
    // Actual queue submission before receiving the terminal source.
    if(!s.backend->SuspendForRecordedSegment())return fail("Live native segment suspend failed");
    s.FlushMeasured();
    if(!s.backend->ResumeAfterRecordedSegment())return fail("Live native segment restore failed");
    return NativePrefixSubmission::Recorded;
  } catch(const std::exception& e) {return fail(e.what());}
    catch(...) {return fail("Unknown native live prefix exception");}
}
bool EorNativeFrameExecutor::SubmitLiveCheckpoints(uint64_t frame,
    std::span<const NativeSegmentBoundary> marks) noexcept {
  if(!state_ || state_->completion_failed || !frame || frame!=state_->live_sequence)return false;
  auto& s=*state_;
  try {
    // No completion claim: after source recovery these labels are no longer
    // usable. Consume them without stopping an otherwise valid live scene.
    if(marks.empty())return true;
    // Revocation, a missing fence, or a contradictory source label is
    // permanent for this owner. Discard its authority, not the scene.
    if(!s.segment_sync->HasSourceAuthority())return true;
    if(!s.segment_fence ||
       marks.size()>NativeSegmentCompletion::Capacity-s.live_checkpoint_count ||
       !ValidNativeSegmentBoundaries(marks,s.live_commands,s.live_device) ||
       !s.segment_completion.CanRecordChronology(frame,marks) ||
       !s.PollSegmentFence()) {
      s.segment_sync->AbandonSourceCheckpoints(marks.size());return true;
    }
    // Only a full ledger containing unobserved signals is retryable.
    // Keep these labels queued; the owner timer will retry after polling.
    if(!s.segment_completion.CanRecordBatch(frame,marks))return false;
    if(!s.backend->SuspendForRecordedSegment())throw std::runtime_error("Live ticket suspend failed");
    s.SignalLiveMarks(marks);
    s.FlushMeasured();
    s.segment_sync->MarkFlushed();
    if(!s.backend->ResumeAfterRecordedSegment())throw std::runtime_error("Live ticket restore failed");
    // Submission is committed; a failed observation must not retry its labels.
    s.PollSegmentFence();
    return true;
  } catch(const std::exception& e) {s.SetFailure(e.what());}
    catch(...) {s.SetFailure("Native live checkpoint failed");}
  AbortLive();return false;
}
NativeFrameSubmission EorNativeFrameExecutor::FinishLive(const xdk::Frame& source,
    const OriginalFullColorOverwrites& overwrites) noexcept {
  if(!state_ || state_->completion_failed)return NativeFrameSubmission::FailedAfterGpu;
  auto& s=*state_;
  if(!s.live || source.sequence!=s.live_sequence || source.calls.size()!=s.live_draws) {
    s.SetFailure("Missing exact live source continuation");
    const bool touched=s.live_began_gpu;const bool recovered=AbortLive();
    return touched || !recovered?NativeFrameSubmission::FailedAfterGpu:NativeFrameSubmission::IncompleteSource;
  }
  try {
    if(!s.backend->SealLiveOpenReplay(source,overwrites))
      throw std::runtime_error("Live source final storage not independently proven");
    s.live->Finish(source);
    const auto marks=std::span<const NativeSegmentBoundary>(source.native_segment_boundaries);
    // A matching final ticket alone cannot authenticate the earlier prefix.
    // Contradictory live labels must also lose previously granted authority.
    if(s.segment_sync->ValidateSealedPrefix(source.sequence,marks,source.commands.size(),
        s.live_device,s.live_checkpoint_count)) {
      const auto remaining=marks.subspan(s.live_checkpoint_count);
      if(!remaining.empty() &&
         remaining.size()<=NativeSegmentCompletion::Capacity-s.live_checkpoint_count &&
         ValidNativeSegmentBoundaries(remaining,source.commands.size(),s.live_device) &&
         s.EnsureSealedCheckpointCapacity(source.sequence,remaining))
        s.SignalLiveMarks(remaining);
      else s.segment_sync->AbandonSourceCheckpoints(remaining.size());
    } else s.segment_sync->AbandonSourceCheckpoints(marks.size());
    if(s.fence && s.pending.NextSignal()) {
      const auto signal=s.pending.NextSignal();s.context->EnqueueSignal(s.fence,signal);
      if(!s.pending.CommitFence(signal))throw std::runtime_error("Native live final fence invariant failed");
      s.FlushMeasured();
      s.segment_sync->MarkFlushed();
      s.last_submitted_frame=source.sequence;s.ResetLive();RetireCompleted();
    } else throw std::runtime_error("Native resource fence unavailable at live terminal");
    if(s.completion_failed)return NativeFrameSubmission::FailedAfterGpu;
    s.last_used_open_replay=true;return NativeFrameSubmission::Submitted;
  } catch(const std::exception& e) {s.SetFailure(e.what());}
    catch(...) {s.SetFailure("Native live terminal exception");}
  AbortLive();return NativeFrameSubmission::FailedAfterGpu;
}
NativeFrameSubmission EorNativeFrameExecutor::Submit(
    const native::FrameGeometry& physical_frame,
    std::span<const aot::BoundIndexedDraw> draws,
    const xdk::Frame& source,
    std::vector<std::shared_ptr<const void>> retained) noexcept {
  if(state_ && state_->live_sequence) {
    state_->SetFailure("Cannot submit a closed frame while a native live source owns the scene");
    return NativeFrameSubmission::IncompleteSource;
  }
  if(state_) {state_->SetFailure("");state_->last_used_open_replay=false;state_->timing={};}
  bool began_gpu=false;
  // A previous GPU failure is NOT proof that this new source frame was
  // submitted. Release only the never-submitted current epoch, including
  // early validation/resize/fence failures. Do not free an earlier
  // in-flight frame or a duplicate source sequence.
  struct UnsubmittedGuard {
    State* state;
    uint64_t sequence;
    const bool& began_gpu;
    ~UnsubmittedGuard() noexcept {
      if(state && state->backend && sequence &&
         sequence>state->last_submitted_frame && !began_gpu)
        state->backend->DiscardUnsubmittedOriginalFontDraws(sequence);
    }
  } unsubmitted{state_.get(),source.sequence,began_gpu};
  if(state_ && state_->completion_failed) {
    state_->SetFailure("Previous GPU completion failed; device recovery required");
    return NativeFrameSubmission::FailedAfterGpu;
  }
  const auto reject=[this](const char* reason) noexcept {
    if(state_)state_->SetFailure(reason);
    return NativeFrameSubmission::IncompleteSource;
  };
  const auto& frame=physical_frame;
  // Timeline planning can allocate and the driver may throw on descriptor
  // queries. A rejected pre-Draw frame must not escape this noexcept API
  // or discard GPU owners retained by an earlier submission.
  try {
    if(!state_ || !state_->backend || !state_->device ||
       !state_->context || !state_->swapchain ||
       !state_->fence || !state_->pending.NextSignal() ||
       (state_->host && (state_->host->Device()!=state_->device ||
                         state_->host->Context()!=state_->context ||
                         state_->host->SwapChain()!=state_->swapchain)) ||
       !state_->backend->UsesNativeHostGpu(state_->device,state_->context) ||
       !state_->shaders || !state_->effects || !state_->reflection || !source.sequence ||
       draws.size()!=source.calls.size() ||
       source.sequence<=state_->last_submitted_frame ||
       !xdk::ValidateOriginalCommandTimeline(source) ||
       !state_->backend->CanReplayOriginalXdkTimeline(source))
      return reject("Original frame ownership, timeline or shader bank validation failed");
    for(size_t i=0;i<draws.size();++i)
      if(draws[i].draw.source_frame!=source.sequence ||
         draws[i].draw.source_ordinal!=i)
        return reject("Original Draw sequence does not match native order");
    if(!native::HasFullNativeCompositePixels(frame.world,frame.composite,
         frame.backbuffer))
      return reject("Native physical frame extent is incomplete");
    // Resize BEFORE DrawIndexed, never inside Present.
    // Borrowed worker handles are already resized by their sole owner.
    // Never resize or physically Present a swapchain owned by that worker.
    if(state_->host && !state_->host->ResizeToClient())return reject("Native swapchain resize unavailable");
    const auto& swap=state_->swapchain->GetDesc();
    if(frame.backbuffer.width!=swap.Width ||
       frame.backbuffer.height!=swap.Height)
      return reject("Native swapchain extent changed");
  } catch (const std::exception& e) {
    return reject(e.what());
  } catch (...) {
    return reject("Unknown native frame validation exception");
  }

  RetireCompleted();
  // Bound retained GPU ownership BEFORE admitting another scene. A failed
  // fence query must not turn every later source frame into another
  // retained allocation. Waiting here cannot partially submit this frame.
  if(state_->completion_failed ||
     (state_->pending.Full() && !state_->WaitForOwners(false))) {
    state_->SetFailure("Cannot prove completion of previous native GPU owners");
    return NativeFrameSubmission::FailedAfterGpu;
  }
  // Reserve the fixed native ownership record BEFORE ReplayAotScene.
  // No allocation, ring parser or console progress is involved in this step.
  if(!state_->pending.Reserve(source.sequence,retained))
    return reject("Native GPU ownership reservation failed");
  try {
    // Diagnostic migration mode. The ordinary complete-frame renderer
    // remains the default until real Windows/Vulkan regression evidence.
    // Do not infer a live front-buffer owner from the previous frame.
    std::optional<OriginalSegmentedReplayPlan> open;
    struct OpenArmGuard {
      DiligentEorDirectBackend& backend;
      ~OpenArmGuard() noexcept {backend.ClearArmedOpenReplay();}
    } open_arm{*state_->backend};
    if(const char* mode=std::getenv("HULK_EOR_SEGMENTED_REPLAY");
       mode && std::strcmp(mode,"1")==0) {
      open=state_->backend->PlanOpenReplay(source);
      if(open && !state_->backend->ArmOpenReplay(open->initial))open.reset();
    }
    // Replay can emit several native queue submissions without depending
    // on the original packet stream. Only source-authenticated standalone
    // ticket prefixes are eligible; nested/ambiguous issues remain on the
    // original synchronization service until source streaming is migrated.
    struct SegmentSubmission {
      State* state;
      const xdk::Frame& source;
      std::span<const NativeSegmentBoundary> marks;
      const OriginalSegmentedReplayPlan* open=nullptr;
      size_t next=0,committed=0;
      bool extended=false,sealed=false;
      void Recorded(size_t prefix) {
        if(open) {
          if(!extended && prefix>=open->initial.commands) {
            if(prefix!=open->initial.commands ||
               !state->backend->ExtendOpenReplay(open->extended))
              throw std::runtime_error("Native open scene extension failed");
            extended=true;
          }
          if(!sealed && prefix>=open->extended.commands) {
            if(!extended || prefix!=open->extended.commands ||
               !state->backend->SealOpenReplay(source))
              throw std::runtime_error("Native open scene terminal sealing failed");
            sealed=true;
          }
        }
        if(!state->segment_fence || !state->segment_sync->HasSourceAuthority() || marks.empty())return;
        while(next<marks.size() && marks[next].prefix<=prefix)++next;
        if(next==committed || !prefix || prefix>source.commands.size())return;
        const auto& last=source.commands[prefix-1];
        const bool final=prefix==source.commands.size();
        const bool intermediate=last.kind==xdk::CommandKind::Resolve &&
            last.gpr[3]!=source.commands.back().gpr[1];
        // The default path retains the established intermediate Resolve
        // boundary. In the opt-in open replay, an exact source ticket can
        // also close a completed Draw/Clear scope; the graph's logical
        // attachments remain owned throughout this host queue submission.
        const bool exact_checkpoint=marks[next-1].prefix==prefix;
        const bool recorded_draw=last.kind==xdk::CommandKind::DrawVertices ||
            last.kind==xdk::CommandKind::DrawIndexedVertices ||
            last.kind==xdk::CommandKind::DrawVerticesUP ||
            last.kind==xdk::CommandKind::EndVertices;
        const bool early=open && exact_checkpoint &&
            (recorded_draw || last.kind==xdk::CommandKind::ClearF);
        const bool submit_now=intermediate || early;
        if(!final && !submit_now)return;
        const auto batch=marks.subspan(committed,next-committed);
        if(!state->EnsureSealedCheckpointCapacity(source.sequence,batch)) {
          // Invalid history or a failed native fence cannot be repaired
          // by later labels. Ordinary capacity pressure has already been
          // resolved using an exact previously flushed fence. Rendering continues.
          state->segment_sync->AbandonSourceCheckpoints(batch.size());
          committed=next;return;
        }
        const auto signal=state->segment_completion.NextSignal();
        // Intermediate Resolve also ends a command buffer in the normal
        // complete-frame route. Its logical source attachments survive,
        // but the physical MRT cache must be reset and RT0/DSV rebound
        // after Flush in BOTH routes.
        const bool restore=submit_now && !final;
        if(restore && !state->backend->SuspendForRecordedSegment())
          throw std::runtime_error("Native segment attachment suspend failed");
        if(!state->segment_sync->BeginSignal()) {
          if(!state->segment_sync->HasSourceAuthority()) {
            // Recovery or owner replacement invalidated source authority. Finish the real
            // graphics transition but never enqueue a source fence label.
            if(restore) {
              state->FlushMeasured();
              if(!state->backend->ResumeAfterRecordedSegment())
                throw std::runtime_error("Native segment attachment restore failed after source recovery");
            }
            committed=next;return;
          }
          throw std::runtime_error("Native segment fence cannot be enqueued twice before Flush");
        }
        state->context->EnqueueSignal(state->segment_fence,signal);
        if(!state->segment_completion.RecordSubmittedBatch(source.sequence,batch,signal))
          throw std::runtime_error("Native segment fence identity invariant failed");
        committed=next;
        if(submit_now && !final) {
          state->FlushMeasured();
          state->segment_sync->MarkFlushed();
          if(restore && !state->backend->ResumeAfterRecordedSegment())
            throw std::runtime_error("Native segment attachment restore failed");
          state->PollSegmentFence();
        }
      }
    } segments{state_.get(),source,source.native_segment_boundaries,open?&*open:nullptr};
    if(!state_->segment_fence || !state_->segment_sync->HasSourceAuthority() || !ValidNativeSegmentBoundaries(
        segments.marks,source.commands.size(),source.commands.back().gpr[0])) {
      state_->segment_sync->AbandonSourceCheckpoints(segments.marks.size());
      segments.marks={};
    }
    aot::NativeReplayProgress progress{};
    if(open || !segments.marks.empty())
      progress={&segments,[](void* opaque,size_t prefix) {
        static_cast<SegmentSubmission*>(opaque)->Recorded(prefix);
      }};
    // Use the append-only recorder for a genuine captured epoch. The
    // diagnostic producer still owns a complete source here; Append itself
    // neither receives nor consults its future terminal command.
    {
      AccumulateMilliseconds replay_elapsed(state_->timing.replay_record_ms);
    if(open && source.native_prefix_epoch && open->extended.draws==draws.size()) {
      aot::OriginalOpenAotRecorder recording(frame,source.sequence,source.commands.back().gpr[0],
          source.commands.back().gpr[1],source.native_prefix_epoch,*state_->shaders,
          *state_->effects,*state_->reflection,*state_->backend,&began_gpu,progress);
      xdk::Frame prefix{};prefix.sequence=source.sequence;
      prefix.native_prefix_epoch=source.native_prefix_epoch;
      const auto append=[&](const OriginalOpenTargetPlan& plan) {
        const auto first=prefix.calls.size();
        prefix.commands.insert(prefix.commands.end(),source.commands.begin()+prefix.commands.size(),
            source.commands.begin()+plan.commands);
        prefix.calls.insert(prefix.calls.end(),source.calls.begin()+first,source.calls.begin()+plan.draws);
        recording.Append(prefix,draws.subspan(first,plan.draws-first));
      };
      append(open->initial);append(open->extended);
      recording.Finish(source);
    } else {
      if(open && open->initial.draws<draws.size()) {
        if(open->initial.draws)progress.first_preflight_draws=open->initial.draws;
        else progress.initial_clear_prefix=open->initial.commands;
      }
      aot::ReplayAotScene(frame,draws,*state_->shaders,*state_->effects,
          *state_->reflection,*state_->backend,&source,&began_gpu,progress);
    }
    }
    if(open && (!segments.extended || !segments.sealed))
      throw std::runtime_error("Native open scene replay did not reach both source boundaries");
    auto* context=state_->context;
    if(state_->fence && state_->pending.NextSignal()) {
      const uint64_t signal=state_->pending.NextSignal();
      context->EnqueueSignal(state_->fence,signal);
      // Record after enqueue, before Flush. If Flush throws the recovery
      // barrier still owns this exact reservation.
      if(!state_->pending.CommitFence(signal))
        throw std::runtime_error("Native GPU fence sequence invariant failed");
      state_->FlushMeasured();
      state_->segment_sync->MarkFlushed();
      RetireCompleted();
      // Admission already bounded outstanding owners before this Draw.
    } else throw std::runtime_error("Native resource fence unavailable at terminal");
    state_->last_submitted_frame=source.sequence;
    if(state_->completion_failed)return NativeFrameSubmission::FailedAfterGpu;
    state_->last_used_open_replay=bool(open);
    return NativeFrameSubmission::Submitted;
  } catch (...) {
    // Preserve the original Draw/binding failure before cleanup changes
    // the state. Fixed-size storage cannot throw from this noexcept API.
    try {throw;}
    catch(const std::exception& e){state_->SetFailure(e.what());}
    catch(...){state_->SetFailure("Unknown native GPU replay exception");}
    state_->segment_sync->AbortUnflushedSignal();
    if(began_gpu) {
      // A closed replay can also have flushed source checkpoints before a
      // later Draw/Resolve fails. This epoch cannot be retried; do not let
      // later tickets fill its abandoned source chronology. Keep native
      // resource retirement independent of the revoked guest authority.
      state_->segment_sync->AbandonSourceCheckpoints(source.native_segment_boundaries.size());
      // A partially submitted frame must never be replayed or replaced by
      // a competing renderer, even if the completion barrier itself fails.
      state_->last_submitted_frame=source.sequence;
      if(!state_->CompletePending())state_->FailResourceCompletion();
      return NativeFrameSubmission::FailedAfterGpu;
    }
    if(!state_->pending.CancelUnsubmitted(source.sequence)) {
      state_->completion_failed=true;
      return NativeFrameSubmission::FailedAfterGpu;
    } // no GPU work consumed this record
    return NativeFrameSubmission::IncompleteSource; // guard releases this epoch
  }
}
void EorNativeFrameExecutor::Shutdown() noexcept {
  if(!state_)return;
  AbortLive();
  state_->segment_sync->AbortUnflushedSignal();
  if(!state_->pending.Empty() && !state_->CompletePending())
    state_->FailResourceCompletion();
  // A destroyed graph owner does not invalidate an actually completed ticket.
  // Retain the shared fence, but never reuse a generation after uncertain Flush.
  if(state_->completion_failed)state_->segment_sync->FailSourceFence();
  else state_->PollSegmentFence();
  // Normal shutdown has observed the real fence. On failed completion,
  // final cleanup still belongs to the renderer/device teardown; no
  // pending frame is credited as completed or retired here.
  state_.reset();
}
} // namespace hulk::eor::gpu
