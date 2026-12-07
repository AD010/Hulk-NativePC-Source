#include "eor_native_frame_executor.h"
#include "eor_diligent_aot_backend.h"
#include "DeviceContext.h"
#include "RenderDevice.h"
#include "SwapChain.h"
#include "Fence.h"
#include "RefCntAutoPtr.hpp"
#include "eor_native_gpu_completion_queue.h"
#include <array>
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <exception>
#include <stdexcept>
#include <utility>

namespace hulk::eor::gpu {
struct EorNativeFrameExecutor::State {
  EorWin32VulkanHost* host=nullptr;
  Diligent::IRenderDevice* device=nullptr;
  Diligent::IDeviceContext* context=nullptr;
  Diligent::ISwapChain* swapchain=nullptr;
  DiligentEorDirectBackend* backend=nullptr;
  const aot::ShaderBank* shaders=nullptr;
  const aot::EffectCatalog* effects=nullptr;
  const aot::ReflectionBank* reflection=nullptr;
  Diligent::RefCntAutoPtr<Diligent::IFence> fence,segment_fence;
  NativeSegmentCompletion segment_completion;
  uint64_t last_submitted_frame=0;
  bool completion_failed=false;
  uint64_t live_sequence=0;
  size_t live_commands=0;
  uint32_t live_draws=0;
  std::shared_ptr<const uint8_t> live_epoch;
  bool last_used_open_replay=false;
  std::array<char,768> failure{};
  void SetFailure(const char* message) noexcept {
    const auto n=(std::min)(std::strlen(message),failure.size()-1);
    std::memcpy(failure.data(),message,n);failure[n]=0;
  }
  NativeGpuCompletionQueue pending;
};
EorNativeFrameExecutor::EorNativeFrameExecutor(
    EorWin32VulkanHost& host,DiligentEorDirectBackend& backend,
    const aot::ShaderBank& shaders,const aot::EffectCatalog& effects,
    const aot::ReflectionBank& reflection) noexcept
    :EorNativeFrameExecutor(host.Device(),host.Context(),host.SwapChain(),
                            backend,shaders,effects,reflection) {
  if(state_)state_->host=&host;
}
EorNativeFrameExecutor::EorNativeFrameExecutor(
    Diligent::IRenderDevice* device,Diligent::IDeviceContext* context,
    Diligent::ISwapChain* swapchain,DiligentEorDirectBackend& backend,
    const aot::ShaderBank& shaders,const aot::EffectCatalog& effects,
    const aot::ReflectionBank& reflection) noexcept {
  try {
    auto state=std::make_unique<State>();
    state->device=device;state->context=context;state->swapchain=swapchain;
    state->backend=&backend;state->shaders=&shaders;
    state->effects=&effects;state->reflection=&reflection;
    if(device && context && swapchain) {
      Diligent::FenceDesc desc{};
      desc.Name="Native EoR original Draw completion";
      desc.Type=Diligent::FENCE_TYPE_CPU_WAIT_ONLY;
      // Vulkan drivers may reject fence allocation during resize or under
      // GPU-memory pressure. Keep the executable native scene runner and
      // fall back to real WaitForIdle; do not silently disable all Draws.
      try {device->CreateFence(desc,&state->fence);}
      catch (...) {state->fence.Release();}
      desc.Name="Native EoR verified source segment completion";
      try {device->CreateFence(desc,&state->segment_fence);}
      catch (...) {state->segment_fence.Release();}
    }
    state_=std::move(state);
  } catch (...) {
    // Without a fence, the executor still has a correct synchronous path.
  }
}
EorNativeFrameExecutor::~EorNativeFrameExecutor() noexcept {Shutdown();}
std::optional<bool> EorNativeFrameExecutor::CompletedSourceSegment(
    uint64_t frame,uint32_t device,uint32_t ticket) noexcept {
  RetireCompleted();
  if(!state_ || !state_->segment_fence)return {};
  return state_->segment_completion.Completed(frame,device,ticket);
}
bool EorNativeFrameExecutor::LastUsedOpenReplay() const noexcept {
  return state_ && state_->last_used_open_replay;
}
const char* EorNativeFrameExecutor::LastFailure() const noexcept {
  return state_?state_->failure.data():"Native frame executor not allocated";
}
void EorNativeFrameExecutor::RetireCompleted() noexcept {
  if(!state_ || !state_->backend || state_->live_sequence)return;
  if(state_->segment_fence) {
    try {state_->segment_completion.Observe(state_->segment_fence->GetCompletedValue());}
    catch(...) {} // no source ticket is completed by an exception
  }
  if(!state_->fence)return;
  try {
    const uint64_t done=state_->fence->GetCompletedValue();
    const auto last=state_->pending.RetireThrough(done);
    if(last)state_->backend->RetireCompletedOriginalFontDraws(last);
  } catch (...) {
    // A lost Vulkan device cannot authorize early freeing of GPU buffers.
  }
}
bool EorNativeFrameExecutor::HasLivePrefix() const noexcept {
  return state_ && state_->live_sequence;
}
bool EorNativeFrameExecutor::CanBeginLivePrefix() noexcept {
  RetireCompleted();
  return state_ && !state_->completion_failed && !state_->live_sequence &&
      state_->host && state_->device && state_->context && state_->swapchain &&
      state_->backend && state_->shaders && state_->effects && state_->reflection &&
      state_->fence && state_->pending.NextSignal() && !state_->pending.Full() &&
      state_->host->Device()==state_->device &&
      state_->host->Context()==state_->context &&
      state_->host->SwapChain()==state_->swapchain &&
      state_->backend->UsesNativeHostGpu(state_->device,state_->context);
}
bool EorNativeFrameExecutor::BeginLivePrefix(const native::FrameGeometry& frame,
    std::span<const aot::BoundIndexedDraw> draws,const xdk::Frame& prefix,
    std::vector<std::shared_ptr<const void>> retained) noexcept {
  if(state_)state_->SetFailure("");
  if(!CanBeginLivePrefix() || !prefix.native_prefix_epoch ||
     prefix.sequence<=state_->last_submitted_frame || draws.empty() ||
     draws.size()!=prefix.calls.size() || draws.size()>UINT32_MAX ||
     !xdk::ValidateOriginalOpenCommandTimeline(prefix)) {
    if(state_)state_->SetFailure("Live prefix admission rejected");
    return false;
  }
  try {
    const auto& swap=state_->swapchain->GetDesc();
    if(swap.Width!=frame.backbuffer.width || swap.Height!=frame.backbuffer.height ||
       !state_->pending.Reserve(prefix.sequence,retained)) {
      state_->SetFailure("Live prefix swapchain extent or ownership reservation rejected");
      return false;
    }
    state_->live_sequence=prefix.sequence;
    state_->live_commands=prefix.commands.size();
    state_->live_draws=static_cast<uint32_t>(draws.size());
    state_->live_epoch=prefix.native_prefix_epoch;
    aot::RecordOriginalAotOpenPrefix(frame,draws,*state_->shaders,*state_->effects,
        *state_->reflection,*state_->backend,prefix);
    if(!state_->backend->SuspendForRecordedSegment())
      throw std::runtime_error("Cannot suspend live Vulkan prefix");
    state_->context->Flush();
    if(!state_->backend->ResumeAfterRecordedSegment())
      throw std::runtime_error("Cannot resume live Vulkan prefix");
    return true;
  } catch(const std::exception& e) {state_->SetFailure(e.what());}
    catch(...) {state_->SetFailure("Native live prefix recording failed");}
  (void)AbortLivePrefix();
  return false;
}
bool EorNativeFrameExecutor::AppendLivePrefix(const native::FrameGeometry& frame,
    std::span<const aot::BoundIndexedDraw> draws,const xdk::Frame& prefix,
    std::vector<std::shared_ptr<const void>> retained) noexcept {
  if(!HasLivePrefix() || state_->completion_failed)return false;
  try {
    if(prefix.sequence!=state_->live_sequence || !prefix.native_prefix_epoch ||
       prefix.native_prefix_epoch!=state_->live_epoch ||
       prefix.commands.size()<=state_->live_commands || prefix.calls.size()<state_->live_draws ||
       prefix.calls.size()>UINT32_MAX || draws.size()!=prefix.calls.size()-state_->live_draws ||
       !xdk::ValidateOriginalOpenCommandTimeline(prefix) ||
       !state_->pending.AppendOwners(prefix.sequence,retained))
      throw std::invalid_argument("Native live delta identity or ownership mismatch");
    if(!state_->backend->AppendOriginalScenePreflight(prefix.sequence,state_->live_draws,draws)) {
      const auto* detail=state_->backend->LastOriginalPreflightFailure();
      throw std::runtime_error(detail && *detail?detail:"Native delta PSO preflight failed");
    }
    aot::RecordOriginalAotOpenDelta(frame,draws,*state_->shaders,*state_->effects,
        *state_->reflection,*state_->backend,prefix,state_->live_commands,state_->live_draws);
    if(!state_->backend->SuspendForRecordedSegment())
      throw std::runtime_error("Cannot suspend live Vulkan delta");
    state_->context->Flush();
    if(!state_->backend->ResumeAfterRecordedSegment())
      throw std::runtime_error("Cannot resume live Vulkan delta");
    state_->live_commands=prefix.commands.size();
    state_->live_draws=static_cast<uint32_t>(prefix.calls.size());
    return true;
  } catch(const std::exception& e) {state_->SetFailure(e.what());}
    catch(...) {state_->SetFailure("Native live delta recording failed");}
  (void)AbortLivePrefix();
  return false;
}
bool EorNativeFrameExecutor::AbortLivePrefix() noexcept {
  if(!state_)return true;
  if(!state_->live_sequence)return !state_->completion_failed;
  // No live path can publish a guest ticket or Present before sealing.
  // A rejected prefix is not a finished source frame.
  state_->backend->AbortScene();
  try {
    state_->context->Flush();state_->context->WaitForIdle();
    const auto last=state_->pending.RetireAfterIdle();
    if(last)state_->backend->RetireCompletedOriginalFontDraws(last);
    state_->live_epoch.reset();state_->live_sequence=0;
    state_->live_commands=state_->live_draws=0;
    return true;
  } catch(...) {
    state_->completion_failed=true;
    state_->SetFailure("Cannot retire live Vulkan prefix; device recovery required");
    return false;
  }
}
NativeFrameSubmission EorNativeFrameExecutor::FinishLivePrefix(
    const native::FrameGeometry& frame,std::span<const aot::BoundIndexedDraw> draws,
    const xdk::Frame& source,std::vector<std::shared_ptr<const void>> retained) noexcept {
  if(!HasLivePrefix() || state_->completion_failed)return NativeFrameSubmission::FailedAfterGpu;
  try {
    if(source.sequence!=state_->live_sequence || !source.native_prefix_epoch ||
       source.native_prefix_epoch!=state_->live_epoch ||
       source.commands.size()<=state_->live_commands || source.calls.size()<state_->live_draws ||
       draws.size()!=source.calls.size()-state_->live_draws ||
       !xdk::ValidateOriginalCommandTimeline(source) ||
       !state_->pending.AppendOwners(source.sequence,retained))
      throw std::invalid_argument("Native live suffix identity or ownership mismatch");
    if(!state_->backend->AppendOriginalScenePreflight(source.sequence,state_->live_draws,draws)) {
      const auto* detail=state_->backend->LastOriginalPreflightFailure();
      throw std::runtime_error(detail && *detail?detail:"Native suffix PSO preflight failed");
    }
    aot::FinishOriginalAotSuffix(frame,draws,*state_->shaders,*state_->effects,
        *state_->reflection,*state_->backend,source,state_->live_commands,state_->live_draws);
    // The actual Composite has now been attempted. Never retry this frame.
    state_->last_submitted_frame=source.sequence;
    const auto signal=state_->pending.NextSignal();
    state_->context->EnqueueSignal(state_->fence,signal);
    if(!state_->pending.CommitFence(signal))throw std::runtime_error("Live suffix fence identity mismatch");
    state_->context->Flush();
    state_->live_epoch.reset();state_->live_sequence=0;
    state_->live_commands=state_->live_draws=0;
    RetireCompleted();
    return NativeFrameSubmission::Submitted;
  } catch(const std::exception& e) {state_->SetFailure(e.what());}
    catch(...) {state_->SetFailure("Native live suffix recording failed");}
  state_->last_submitted_frame=source.sequence;
  (void)AbortLivePrefix();
  return NativeFrameSubmission::FailedAfterGpu;
}
NativeFrameSubmission EorNativeFrameExecutor::Submit(
    const native::FrameGeometry& physical_frame,
    std::span<const aot::BoundIndexedDraw> draws,
    const xdk::Frame& source,
    std::vector<std::shared_ptr<const void>> retained) noexcept {
  if(state_) {state_->SetFailure("");state_->last_used_open_replay=false;}
  if(HasLivePrefix())return NativeFrameSubmission::FailedAfterGpu;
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
  if(state_->pending.Full()) {
    try {
      if(state_->fence && state_->pending.FrontSignal()) {
        state_->fence->Wait(state_->pending.FrontSignal());
        RetireCompleted();
      }
      if(state_->pending.Full()) {
        state_->context->Flush();
        state_->context->WaitForIdle();
        const auto last=state_->pending.RetireAfterIdle();
        if(last)state_->backend->RetireCompletedOriginalFontDraws(last);
      }
    } catch (...) {
      state_->completion_failed=true;
      state_->SetFailure("Cannot retire original GPU owners before next frame");
      return NativeFrameSubmission::FailedAfterGpu;
    }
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
        if(!state->segment_fence || marks.empty())return;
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
        state->segment_completion.Observe(state->segment_fence->GetCompletedValue());
        if(!state->segment_completion.CanRecordBatch(source.sequence,batch)) {
          // A saturated ledger cannot claim completion. Skip its labels;
          // do not stall or invalidate an otherwise correct native frame.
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
        state->context->EnqueueSignal(state->segment_fence,signal);
        if(!state->segment_completion.RecordSubmittedBatch(source.sequence,batch,signal))
          throw std::runtime_error("Native segment fence identity invariant failed");
        committed=next;
        if(submit_now && !final) {
          state->context->Flush();
          if(restore && !state->backend->ResumeAfterRecordedSegment())
            throw std::runtime_error("Native segment attachment restore failed");
          state->segment_completion.Observe(state->segment_fence->GetCompletedValue());
        }
      }
    } segments{state_.get(),source,source.native_segment_boundaries,open?&*open:nullptr};
    if(!state_->segment_fence || !ValidNativeSegmentBoundaries(
        segments.marks,source.commands.size(),source.commands.back().gpr[0]))
      segments.marks={};
    aot::NativeReplayProgress progress{};
    if(open || !segments.marks.empty())
      progress={&segments,[](void* opaque,size_t prefix) {
        static_cast<SegmentSubmission*>(opaque)->Recorded(prefix);
      }};
    // Admit the next Draw/PSO batch only after the initial real source
    // segment has recorded. Zero-draw initial stages retain full preflight.
    if(open && open->initial.draws && open->initial.draws<draws.size())
      progress.first_preflight_draws=open->initial.draws;
    aot::ReplayAotScene(frame,draws,*state_->shaders,*state_->effects,
        *state_->reflection,*state_->backend,&source,&began_gpu,progress);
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
      context->Flush();
      RetireCompleted();
      // Admission already bounded outstanding owners before this Draw.
    } else {
      // No Vulkan fence available: retain all owners through completion.
      context->Flush();
      context->WaitForIdle();
      const auto last=state_->pending.RetireAfterIdle();
      if(last)state_->backend->RetireCompletedOriginalFontDraws(last);
    }
    state_->last_submitted_frame=source.sequence;
    state_->last_used_open_replay=bool(open);
    return NativeFrameSubmission::Submitted;
  } catch (...) {
    // Preserve the original Draw/binding failure before cleanup changes
    // the state. Fixed-size storage cannot throw from this noexcept API.
    try {throw;}
    catch(const std::exception& e){state_->SetFailure(e.what());}
    catch(...){state_->SetFailure("Unknown native GPU replay exception");}
    if(began_gpu) {
      // A partially submitted frame must never be replayed or replaced by
      // a competing renderer, even if the completion barrier itself fails.
      state_->last_submitted_frame=source.sequence;
      try {
        auto* context=state_->context;
        context->Flush();context->WaitForIdle();
        const auto last=state_->pending.RetireAfterIdle();
        if(last)state_->backend->RetireCompletedOriginalFontDraws(last);
      } catch (...) {
        // Retain unfenced owners, forbid further submissions on this
        // executor, and require host/device recovery before reuse.
        state_->completion_failed=true;
      }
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
  if(HasLivePrefix())(void)AbortLivePrefix();
  if(!state_->pending.Empty()) {
    try {
      auto* context=state_->context;
      if(context) {
        context->Flush();context->WaitForIdle();
        const auto last=state_->pending.RetireAfterIdle();
        if(last)state_->backend->RetireCompletedOriginalFontDraws(last);
      }
    } catch (...) {}
  }
  // Release pending original asset owners only after GPU completion.
  // On device loss, the renderer's device teardown owns final cleanup.
  state_.reset();
}
} // namespace hulk::eor::gpu
