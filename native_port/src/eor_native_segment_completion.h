#pragma once
#include "eor_native_fence_issue.h"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <memory>
#include <mutex>
#include <type_traits>
#include <span>

namespace hulk::eor::gpu {
// A source ticket is a label on an immutable command prefix, not a GPU
// fence value. The native renderer only advances a prefix after actual
// recording and submission to its own graphics queue.
// The two words constructed by USA 82885958 are the issued ticket
// and (segment & 3) | cursor. Retain the raw source fields too, so a
// different original segment cannot masquerade as the same checkpoint.
// This is identity metadata, not permission to modify guest memory.
struct OriginalFenceWritebackIdentity {
  uint32_t address=0,segment=0,cursor=0;
  constexpr uint32_t EncodedCursor() const noexcept {return (segment&3u)|cursor;}
  constexpr bool Valid() const noexcept {
    return address && !(address&3u) && uint64_t(address)+8u<=0x100000000ull;
  }
  constexpr bool operator==(const OriginalFenceWritebackIdentity&) const noexcept=default;
};
struct NativeSegmentBoundary {
  uint32_t device=0,ticket=0,prefix=0;
  std::optional<OriginalFenceWritebackIdentity> writeback{};
  constexpr bool operator==(const NativeSegmentBoundary&) const noexcept=default;
};
// Original USA 82885958 writes ticket and cursor, then increments issued
// by two (82885A34..82885A38). Wrap to zero is intentional.
constexpr bool MatchesOriginalTicketIssue(uint32_t before,uint32_t after) noexcept {
  return uint32_t(before+2u)==after;
}
// A source frame may cross the 32-bit counter's zero boundary, but its
// entire ticket span must remain in a single unambiguous modular half-range.
// Checking only adjacent pairs accepts a complete wrap and duplicate ticket.
// Keep the first-ticket anchor even when completed records are retired.
class NativeSegmentChronology final {
 public:
  bool Append(const NativeSegmentBoundary& mark,size_t command_count,uint32_t device) noexcept {
    if(!device || mark.device!=device || !mark.prefix || mark.prefix>command_count ||
       (mark.writeback && !mark.writeback->Valid()))return false;
    if(last_device_) {
      const uint32_t delta=mark.ticket-last_ticket_;
      if(mark.device!=last_device_ || mark.prefix<last_prefix_ || !delta ||
         (delta&1u) || uint64_t(distance_)+delta>=0x80000000ull)return false;
      distance_+=delta;
    }
    last_device_=mark.device;last_ticket_=mark.ticket;last_prefix_=mark.prefix;
    return true;
  }
 private:
  // A valid mark always has a nonzero device. The chronology does not
  // consume the writeback identity; retain only the initialized scalars.
  uint32_t last_device_=0,last_ticket_=0,last_prefix_=0,distance_=0;
};
inline bool ValidNativeSegmentBoundaries(std::span<const NativeSegmentBoundary> marks,
    size_t command_count,uint32_t device) noexcept {
  NativeSegmentChronology chronology;
  for(const auto& mark:marks)if(!chronology.Append(mark,command_count,device))return false;
  return true;
}
// Fixed host-side ledger; no dependency on original ring memory. Pending
// records are admitted only after EnqueueSignal succeeds. Observing a
// larger counter than the last submitted signal is never completion.
// Exact ticket/frame lookup avoids confusion after 32-bit ticket wrap.
// This is NOT authority to publish guest writeback or emulate IRQs.
class NativeSegmentCompletion final {
 public:
  static constexpr size_t Capacity=256;
  struct Record {uint64_t frame=0,signal=0;NativeSegmentBoundary boundary{};bool delivered=false;};
  uint64_t NextSignal() const noexcept {return last_signal_>=UINT64_MAX-1u?0:last_signal_+1u;}
  // Distinguish a permanent chronology violation from transient capacity
  // pressure. The render owner may retry only the latter after observing
  // a real flushed fence; a conflicting label cannot become valid later.
  bool CanRecordChronology(uint64_t frame,std::span<const NativeSegmentBoundary> marks) const noexcept {
    if(!frame || marks.empty() || marks.size()>Capacity || !NextSignal())return false;
    if(frame<latest_frame_)return false;
    NativeSegmentChronology chronology{};
    if(frame==latest_frame_)chronology=chronology_;
    for(const auto& mark:marks)
      if(!chronology.Append(mark,UINT32_MAX,marks.front().device))return false;
    return true;
  }
  // Return the exact already-issued fence value which frees enough
  // slots for this batch. Zero means no wait; nullopt means invalid
  // chronology, not temporary pressure. No guest ticket is a host fence.
  std::optional<uint64_t> CompletionNeededForBatch(uint64_t frame,
      std::span<const NativeSegmentBoundary> marks) const noexcept {
    if(!CanRecordChronology(frame,marks))return {};
    if(marks.size()<=Capacity-size_)return uint64_t{0};
    const size_t evict=marks.size()-(Capacity-size_);
    const auto signal=records_[(first_+evict-1u)%Capacity].signal;
    return signal<=completed_?uint64_t{0}:signal;
  }
  bool CanRecordBatch(uint64_t frame,std::span<const NativeSegmentBoundary> marks) const noexcept {
    const auto needed=CompletionNeededForBatch(frame,marks);
    return needed && !*needed;
  }
  // Multiple source checkpoints covered by the SAME real queue submission
  // share one host signal. Vulkan forbids listing the same timeline
  // semaphore twice in one submit; never enqueue one signal per ticket.
  bool RecordSubmittedBatch(uint64_t frame,std::span<const NativeSegmentBoundary> marks,
      uint64_t signal) noexcept {
    if(signal!=NextSignal() || !CanRecordBatch(frame,marks))return false;
    if(frame!=latest_frame_)chronology_=NativeSegmentChronology{};
    latest_frame_=frame;
    // CanRecordBatch already proved every append on an isolated copy.
    for(const auto& mark:marks)(void)chronology_.Append(mark,UINT32_MAX,marks.front().device);
    while(size_+marks.size()>Capacity) {
      // The observational ledger may retire completed labels, but an
      // independent writer cannot skip an unconsumed original checkpoint.
      if(!records_[first_].delivered)writeback_history_lost_=true;
      first_=(first_+1)%Capacity;--size_;
    }
    for(const auto& boundary:marks) {
      records_[(first_+size_)%Capacity]={frame,signal,boundary};
      ++size_;
    }
    last_signal_=signal;
    return true;
  }
  bool Observe(uint64_t completed) noexcept {
    if(completed<completed_ || completed>last_signal_)return false;
    completed_=completed;return true;
  }
  // Observation only: visit each retained label newly covered by the
  // actual host fence. This does not deliver guest memory or IRQs.
  template<class Visit>
  void VisitCompletedAfter(uint64_t previous,Visit&& visit) const noexcept {
    static_assert(std::is_nothrow_invocable_v<Visit&,const Record&,uint64_t>);
    if(previous>=completed_)return;
    for(size_t i=0;i<size_;++i) {
      const auto& r=records_[(first_+i)%Capacity];
      if(r.signal>completed_)break;
      if(r.signal>previous)visit(r,completed_);
    }
  }
  std::optional<bool> Completed(uint64_t frame,uint32_t device,uint32_t ticket) const noexcept {
    for(size_t i=0;i<size_;++i) {
      const auto& r=records_[(first_+i)%Capacity];
      if(r.frame==frame && r.boundary.device==device && r.boundary.ticket==ticket)
        return r.signal<=completed_;
    }
    return {};
  }
  // Only a real observed host fence releases the exact immutable identity.
  // A missing witness, pending/evicted ticket, or wrong frame/device gives
  // no record. The guest callback/memory owner is still a separate gate.
  std::optional<NativeSegmentBoundary> CompletedWriteback(uint64_t frame,uint32_t device,
      uint32_t ticket) const noexcept {
    for(size_t i=0;i<size_;++i) {
      const auto& r=records_[(first_+i)%Capacity];
      if(r.frame==frame && r.boundary.device==device && r.boundary.ticket==ticket) {
        if(r.signal<=completed_ && r.boundary.writeback)return r.boundary;
        return {};
      }
    }
    return {};
  }
  // Queue-owner thread only. A future independent physical writer must
  // also authenticate the expected boundary at actual source submission.
  // Deliver exactly the oldest outstanding checkpoint after its real
  // fence completes. False from the callback MUST mean no side effects;
  // it must preflight both words before writing either and never throw.
  // No skipping missing witnesses, duplicate deliveries or evicted labels.
  template<class Commit>
  bool TryCommitWriteback(uint64_t frame,const NativeSegmentBoundary& expected,Commit&& commit) noexcept {
    static_assert(std::is_nothrow_invocable_r_v<bool,Commit&,const NativeSegmentBoundary&>);
    if(writeback_history_lost_ || !expected.writeback || !expected.writeback->Valid())return false;
    for(size_t i=0;i<size_;++i) {
      auto& r=records_[(first_+i)%Capacity];
      if(r.delivered)continue;
      if(r.frame!=frame || r.boundary!=expected || r.signal>completed_)return false;
      // Original issue increments by two. Observational labels may have
      // gaps, but a sole physical writer cannot cross an unproven gap,
      // device change or destination lifetime change. Retain this anchor
      // across frame boundaries and ledger eviction; no guessed reset.
      if(last_writeback_ && (last_writeback_->device!=r.boundary.device ||
         last_writeback_->writeback->address!=r.boundary.writeback->address ||
         uint32_t(r.boundary.ticket-last_writeback_->ticket)!=2u)) {
        writeback_history_lost_=true;return false;
      }
      if(!commit(r.boundary))return false;
      last_writeback_=r.boundary;
      r.delivered=true;
      return true;
    }
    return false;
  }
  // A closed source epoch must extend every already submitted checkpoint,
  // not just contain the last ticket. This verifies labels, not GPU completion.
  // expected_count is owned by the live executor; missing/evicted records fail.
  bool MatchesSubmittedPrefix(uint64_t frame,std::span<const NativeSegmentBoundary> marks,
      size_t expected_count) const noexcept {
    if(!frame || expected_count>Capacity || expected_count>marks.size())return false;
    size_t matched=0;
    for(size_t i=0;i<size_;++i) {
      const auto& r=records_[(first_+i)%Capacity];
      if(r.frame!=frame)continue;
      if(matched>=expected_count || r.boundary!=marks[matched])return false;
      ++matched;
    }
    return matched==expected_count;
  }
  uint64_t LastSubmitted() const noexcept {return last_signal_;}
  uint64_t LastCompleted() const noexcept {return completed_;}
  // A replacement GPU fence has no proof of the old physical writer's
  // ticket/address chronology. Keep observation separate from permission
  // to deliver guest memory, including after further owner replacements.
  bool HasPristineWritebackHistory() const noexcept {
    return !writeback_history_lost_ && !last_signal_;
  }
  void AbandonWritebackHistory() noexcept {writeback_history_lost_=true;}
 private:
  std::array<Record,Capacity> records_{};
  size_t first_=0,size_=0;
  uint64_t last_signal_=0,completed_=0,latest_frame_=0;
  bool writeback_history_lost_=false;
  std::optional<NativeSegmentBoundary> last_writeback_;
  NativeSegmentChronology chronology_;
};
// Original recovery 828946A0 may force the guest completion word to
// issued-2 without native GPU completion. Once entered, the original
// synchronization owner is no longer authenticated. This process-lifetime
// latch revokes only source-label authority, not native rendering or the
// separate GPU resource-lifetime fence. A scene/device replacement cannot
// re-authorize it; a future explicit guest service reset needs its own proof.
class OriginalSegmentAuthority final {
 public:
  bool Valid() const noexcept {return !revoked_.load(std::memory_order_acquire);}
  // A missed complete Present can lose source labels without invalidating
  // later observational GPU fences. A physical writer cannot cross that
  // gap, even if the renderer creates a new device or its first ledger.
  bool WritebackValid() const noexcept {
    return Valid() && !writeback_abandoned_.load(std::memory_order_acquire);
  }
  void AbandonPhysicalWriteback() noexcept {
    std::lock_guard lock(commit_mutex_);
    writeback_abandoned_.store(true,std::memory_order_release);
  }
  template<class Commit>
  bool TryCommitPhysicalWriteback(Commit&& commit) noexcept {
    static_assert(std::is_nothrow_invocable_r_v<bool,Commit&>);
    std::lock_guard lock(commit_mutex_);
    return WritebackValid() && commit();
  }
  void Revoke() noexcept {
    std::lock_guard lock(commit_mutex_);
    revoked_.store(true,std::memory_order_release);
  }
  // The callback is a bounded, non-reentrant CPU memory transaction only.
  // Never wait for GPU progress, dispatch guest IRQs or enter recovery
  // while holding this lock. Recovery revokes before its original body.
  template<class Commit>
  bool TryCommit(Commit&& commit) noexcept {
    static_assert(std::is_nothrow_invocable_r_v<bool,Commit&>);
    std::lock_guard lock(commit_mutex_);
    return Valid() && commit();
  }
 private:
  std::mutex commit_mutex_;
  std::atomic<bool> revoked_{false};
  std::atomic<bool> writeback_abandoned_{false};
};
inline OriginalSegmentAuthority g_original_segment_authority;
// A recognized original issue is not optional once the real body runs.
// If its post-call proof or ledger insertion fails, later labels cannot
// fill that hole. The original service still performs its normal delivery.
class OriginalSegmentIssueGuard final {
 public:
  OriginalSegmentIssueGuard(OriginalSegmentAuthority& authority,bool recognized) noexcept
      :authority_(authority),pending_(recognized) {}
  OriginalSegmentIssueGuard(const OriginalSegmentIssueGuard&)=delete;
  OriginalSegmentIssueGuard& operator=(const OriginalSegmentIssueGuard&)=delete;
  ~OriginalSegmentIssueGuard() noexcept {if(pending_)authority_.Revoke();}
  void Recorded() noexcept {pending_=false;}
 private:
  OriginalSegmentAuthority& authority_;
  bool pending_;
};
// A native fence and its monotonically numbered ledger are one generation.
// Scene/attachment owners may be replaced within the same device/context
// lifetime. The queue owner alone may acquire, observe or mutate this object.
// A failed generation is deliberately retained until the owner changes;
// recreating its fence in place could incorrectly reuse an issued signal.
template<class Device,class Context,class Fence>
struct NativeSegmentSyncGeneration {
  Device* const device;
  Context* const context;
  Fence fence{};
  NativeSegmentCompletion completion;
  bool failed=false;
  uint64_t signal_pending=0; // exact reserved host signal, zero means none
  uint64_t flushed_signal=0;
  bool source_invalidated=false;
  bool retired=false;
  OriginalSegmentAuthority* const authority;
  NativeSegmentSyncGeneration(Device* d,Context* c,OriginalSegmentAuthority* source=nullptr)
      :device(d),context(c),authority(source) {}
  bool HasRecordedAuthority() const noexcept {
    return !failed && !source_invalidated && (!authority || authority->Valid());
  }
  bool HasSourceAuthority() const noexcept {
    return !retired && HasRecordedAuthority();
  }
  // Replacing the device/context makes this generation historical only.
  // A still-referenced old executor cannot submit new source labels or
  // confirm an unflushed signal on behalf of its replacement.
  void RetireForReplacement() noexcept {
    completion.AbandonWritebackHistory();
    AbortUnflushedSignal();
    retired=true;
  }
  // A contradicted or abandoned live prefix cannot authorize guest signals,
  // even if its Vulkan fence completed. Preserve the independent resource
  // retirement fence and prevent a new scene/device from restoring authority.
  void InvalidateSource() noexcept {
    source_invalidated=true;
    if(authority)authority->Revoke();
  }
  // A permanently discarded nonempty batch creates a hole in the original
  // issue chronology. No later completed label can repair it. Empty batches
  // are normal and transient admission failures must not call this method.
  void AbandonSourceCheckpoints(size_t count) noexcept {
    if(count)InvalidateSource();
  }
  bool ValidateSealedPrefix(uint64_t frame,std::span<const NativeSegmentBoundary> marks,
      size_t command_count,uint32_t device_id,size_t submitted_count) noexcept {
    if(!HasSourceAuthority())return false;
    const bool matches=completion.MatchesSubmittedPrefix(frame,marks,submitted_count);
    if(matches && ValidNativeSegmentBoundaries(marks,command_count,device_id))return true;
    if(submitted_count || !matches)InvalidateSource();
    return false;
  }
  // An exact source-submission witness is still required at the call site.
  // This is the transaction boundary, not permission to seize PM4 ownership.
  template<class Commit>
  bool TryCommitWriteback(uint64_t frame,const NativeSegmentBoundary& expected,Commit&& commit) noexcept {
    // A ledger observation alone is not queue-submission authority. The
    // completed value must also belong to a successfully flushed native
    // signal. A later pending signal does not invalidate an older flush.
    const auto flushed=[&]() noexcept {
      return completion.LastCompleted()<=flushed_signal;
    };
    if(!authority || !HasSourceAuthority() || !flushed())return false;
    return authority->TryCommitPhysicalWriteback([&]() noexcept {
      return HasSourceAuthority() && flushed() &&
          completion.TryCommitWriteback(frame,expected,commit);
    });
  }
  // The physical transaction is callable only by the queue owner after
  // exclusive transport ownership and a pinned writable mapping have
  // been established by its caller. Existing SDK delivery must not run
  // for a transferred pair. Keep all ledger/authority checks centralized.
  template<class Lease,class Store>
  bool TryDeliverPhysicalWriteback(uint64_t frame,const NativeSegmentBoundary& expected,
      Lease&& acquire,Store&& store) noexcept {
    return TryCommitWriteback(frame,expected,[&](const NativeSegmentBoundary& boundary) noexcept {
      const auto& identity=*boundary.writeback;
      const auto pair=xdk::PlanNativeFencePhysicalPair(identity.address,identity.segment,
          identity.cursor,boundary.ticket);
      return pair && xdk::DeliverNativeFencePhysicalPair(*pair,acquire,store);
    });
  }
  bool Matches(Device* d,Context* c) const noexcept {
    return d && c && device==d && context==c;
  }
  // Exactly one enqueue of this fence is allowed before the real queue
  // Flush. An exception with an outstanding signal poisons the generation;
  // an unrelated frame rejection after Flush does not.
  bool BeginSignal() noexcept {
    if(!HasSourceAuthority() || signal_pending)return false;
    signal_pending=completion.NextSignal();
    return signal_pending!=0;
  }
  void MarkFlushed() noexcept {
    if(!signal_pending)return;
    // Only the precise record associated with this enqueue may be
    // certified. A missed or duplicate ledger append poisons the fence.
    if(retired || completion.LastSubmitted()!=signal_pending) {
      FailSourceFence();return;
    }
    flushed_signal=signal_pending;signal_pending=0;
  }
  // A failed native fence no longer proves a continuous source writeback
  // history. Retain the process-wide physical-writer prohibition even if
  // the entire persistent GPU resource owner is subsequently recreated.
  // Observation on a later independent generation remains available for QA.
  void FailSourceFence() noexcept {
    failed=true;
    signal_pending=0;
    completion.AbandonWritebackHistory();
    if(authority)authority->AbandonPhysicalWriteback();
  }
  void AbortUnflushedSignal() noexcept {
    if(signal_pending)FailSourceFence();
  }
  // Scheduling hint only. Polling a flushed signal does not authorize
  // guest writeback; an unflushed or revoked signal needs no timer.
  bool NeedsObservation() const noexcept {
    return HasSourceAuthority() && flushed_signal>completion.LastCompleted();
  }
  bool Observe(uint64_t completed) noexcept {
    if(!HasSourceAuthority())return false;
    if(completed<=flushed_signal && completion.Observe(completed))return HasSourceAuthority();
    FailSourceFence();return false;
  }
  std::optional<bool> Completed(uint64_t frame,uint32_t device_id,uint32_t ticket) const noexcept {
    if(!HasRecordedAuthority())return {};
    const auto result=completion.Completed(frame,device_id,ticket);
    // After retirement, report only facts observed before replacement.
    if(retired && (!result || !*result))return {};
    return HasRecordedAuthority()?result:std::nullopt;
  }
  std::optional<NativeSegmentBoundary> CompletedWriteback(uint64_t frame,uint32_t device_id,
      uint32_t ticket) const noexcept {
    if(!HasRecordedAuthority())return {};
    const auto result=completion.CompletedWriteback(frame,device_id,ticket);
    return HasRecordedAuthority()?result:std::nullopt;
  }
};
template<class Generation,class Device,class Context>
std::shared_ptr<Generation> AcquireNativeSegmentSyncGeneration(Device* device,Context* context,
    std::shared_ptr<Generation>* persistent) {
  if(persistent && *persistent && (*persistent)->Matches(device,context))return *persistent;
  auto next=std::make_shared<Generation>(device,context);
  if(persistent && device && context) {
    if(*persistent) {
      auto& previous=**persistent;
      const bool pristine=previous.completion.HasPristineWritebackHistory() &&
          !previous.signal_pending && !previous.failed && previous.HasSourceAuthority();
      // Retired owners may still be referenced by their old executor.
      // Never permit two physical writers, and never treat an empty new
      // fence ledger as proof of a guest reset. A pristine old ledger is
      // the only replacement that does not discard source chronology.
      previous.RetireForReplacement();
      if(!pristine) {
        next->completion.AbandonWritebackHistory();
        // A new persistent owner must not accidentally reset the same
        // source service's physical-writer authority.
        if(previous.authority)previous.authority->AbandonPhysicalWriteback();
      }
    }
    *persistent=next;
  }
  return next;
}
} // namespace hulk::eor::gpu
