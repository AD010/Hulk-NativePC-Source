#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace hulk::eor::gpu {
// A source ticket is a label on an immutable command prefix, not a GPU
// fence value. The native renderer only advances a prefix after actual
// recording and submission to its own graphics queue.
struct NativeSegmentBoundary {
  uint32_t device=0,ticket=0,prefix=0;
  constexpr bool operator==(const NativeSegmentBoundary&) const noexcept=default;
};
// Original USA 82885958 writes ticket and cursor, then increments issued
// by two (82885A34..82885A38). Wrap to zero is intentional.
constexpr bool MatchesOriginalTicketIssue(uint32_t before,uint32_t after) noexcept {
  return uint32_t(before+2u)==after;
}
inline bool ValidNativeSegmentBoundaries(std::span<const NativeSegmentBoundary> marks,
    size_t command_count,uint32_t device) noexcept {
  uint32_t previous_prefix=0;
  std::optional<uint32_t> previous_ticket;
  for(const auto& m:marks) {
    if(!device || m.device!=device || !m.prefix || m.prefix>command_count ||
       m.prefix<previous_prefix)return false;
    if(previous_ticket) {
      const uint32_t delta=m.ticket-*previous_ticket;
      if(!delta || (delta&1u) || delta>=0x80000000u)return false;
    }
    previous_prefix=m.prefix;previous_ticket=m.ticket;
  }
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
  struct Record {uint64_t frame=0,signal=0;NativeSegmentBoundary boundary{};};
  uint64_t NextSignal() const noexcept {return last_signal_==UINT64_MAX?0:last_signal_+1u;}
  bool CanRecordBatch(uint64_t frame,std::span<const NativeSegmentBoundary> marks) const noexcept {
    if(!frame || marks.empty() || marks.size()>Capacity || !NextSignal())return false;
    if(!ValidNativeSegmentBoundaries(marks,UINT32_MAX,marks.front().device))return false;
    if(size_) {
      const auto& last=records_[(first_+size_-1)%Capacity];
      const auto& b=marks.front();
      if(frame<last.frame || (frame==last.frame &&
          (b.device!=last.boundary.device || b.prefix<last.boundary.prefix ||
           !uint32_t(b.ticket-last.boundary.ticket) ||
           (uint32_t(b.ticket-last.boundary.ticket)&1u) ||
           uint32_t(b.ticket-last.boundary.ticket)>=0x80000000u)))return false;
    }
    size_t evict=0;
    while(evict<size_ && records_[(first_+evict)%Capacity].signal<=completed_)++evict;
    return size_-evict+marks.size()<=Capacity;
  }
  // Multiple source checkpoints covered by the SAME real queue submission
  // share one host signal. Vulkan forbids listing the same timeline
  // semaphore twice in one submit; never enqueue one signal per ticket.
  bool RecordSubmittedBatch(uint64_t frame,std::span<const NativeSegmentBoundary> marks,
      uint64_t signal) noexcept {
    if(signal!=NextSignal() || !CanRecordBatch(frame,marks))return false;
    while(size_+marks.size()>Capacity) {first_=(first_+1)%Capacity;--size_;}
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
  std::optional<bool> Completed(uint64_t frame,uint32_t device,uint32_t ticket) const noexcept {
    for(size_t i=0;i<size_;++i) {
      const auto& r=records_[(first_+i)%Capacity];
      if(r.frame==frame && r.boundary.device==device && r.boundary.ticket==ticket)
        return r.signal<=completed_;
    }
    return {};
  }
  uint64_t LastSubmitted() const noexcept {return last_signal_;}
  uint64_t LastCompleted() const noexcept {return completed_;}
 private:
  std::array<Record,Capacity> records_{};
  size_t first_=0,size_=0;
  uint64_t last_signal_=0,completed_=0;
};
} // namespace hulk::eor::gpu
