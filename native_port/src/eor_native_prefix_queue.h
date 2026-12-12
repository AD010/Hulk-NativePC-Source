#pragma once
#include "eor_native_segment_completion.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>

namespace hulk::eor::gpu {
// Source commands are captured at entry, before their original function
// has emitted them. KickSegment/NewSegment do not record a Draw/Clear or
// attachment binding. They may legitimately contain the fence issue.
// A single atomic stamp prevents a zero-depth ABA across a capture read.
// Segment scopes may be traversed only by their own producer thread.
class NativeSourceScopeEpoch final {
 public:
  static constexpr uint32_t MaxDepth=1023u;
  struct Stamp {
    uint64_t value=0;
    bool CanPublish(uint32_t local_segments) const noexcept {
      return !(value&Poison) && !(value&DepthMask) &&
          ((value>>10u)&DepthMask)==local_segments;
    }
    bool operator==(const Stamp&) const noexcept=default;
  };
  Stamp Read() const noexcept {return {state_.load(std::memory_order_acquire)};}
  bool Matches(Stamp stamp,uint32_t local_segments) const noexcept {
    const auto now=Read();return now==stamp && now.CanPublish(local_segments);
  }
  bool Enter(bool segment) noexcept {return Change(segment,true);}
  bool Leave(bool segment) noexcept {return Change(segment,false);}
 private:
  static constexpr uint64_t DepthMask=MaxDepth,EpochUnit=1ull<<20u,Poison=1ull<<63u;
  static constexpr uint64_t EpochMask=(Poison-1u)&~(EpochUnit-1u);
  bool Change(bool segment,bool enter) noexcept {
    const unsigned shift=segment?10u:0u;
    const uint64_t unit=1ull<<shift;
    auto old=state_.load(std::memory_order_relaxed);
    for(;;) {
      if(old&Poison)return false;
      const auto depth=(old>>shift)&DepthMask;
      const bool invalid=(old&EpochMask)==EpochMask || (enter?depth==DepthMask:depth==0u);
      const auto next=invalid?old|Poison:(enter?old+EpochUnit+unit:old+EpochUnit-unit);
      if(state_.compare_exchange_weak(old,next,std::memory_order_acq_rel,std::memory_order_relaxed))
        return !invalid;
    }
  }
  std::atomic<uint64_t> state_{0};
};
// All positions are source-logical, never guest addresses or hardware
// packet offsets. The producer and consumer must share one external mutex.
struct NativePrefixRange {
  uint64_t frame=0;
  uint32_t command_begin=0,draw_begin=0,command_count=0,draw_count=0;
  constexpr bool operator==(const NativePrefixRange&) const noexcept=default;
};
struct NativePrefixPosition {uint32_t command=0,draw=0;};
enum class NativePrefixAdmission { Accepted, Invalid, Full };
template<class Payload,std::size_t Slots=128,uint32_t Commands=65536,uint32_t Draws=8192>
class NativePrefixQueue final {
  static_assert(Slots>0 && Commands>0 && Draws>0);
  static_assert(std::is_nothrow_move_constructible_v<Payload>);
 public:
  static constexpr std::size_t CheckpointsPerEntry=16;
  struct Entry {
    NativePrefixRange range;
    Payload payload;
    std::optional<NativeSegmentBoundary> checkpoint{};
    std::array<NativeSegmentBoundary,CheckpointsPerEntry-1> checkpoint_tail{};
    uint8_t checkpoint_tail_count=0;
    std::size_t CheckpointCount() const noexcept {
      return checkpoint?1u+checkpoint_tail_count:0u;
    }
    const NativeSegmentBoundary& CheckpointAt(std::size_t index) const noexcept {
      return index?checkpoint_tail[index-1u]:*checkpoint;
    }
  };
  bool Begin(uint64_t frame) noexcept {
    if(!frame || frame<=frame_ || (frame_ && !closed_))return false;
    frame_=frame;position_={};chronology_=NativeSegmentChronology{};valid_=true;closed_=false;return true;
  }
  bool Active(uint64_t frame) const noexcept {return frame_==frame && valid_ && !closed_;}
  NativePrefixPosition Position() const noexcept {return position_;}
  uint64_t Frame() const noexcept {return frame_;}
  void Invalidate(uint64_t frame) noexcept {if(frame==frame_)valid_=false;}
  // Failure never evicts an accepted chunk. A gap invalidates the
  // producer epoch; subsequent frames may still use the same queue.
  NativePrefixAdmission Push(NativePrefixRange r,Payload&& payload) noexcept {
    if(!Active(r.frame) || !r.command_count ||
       r.command_begin!=position_.command || r.draw_begin!=position_.draw ||
       r.draw_count>r.command_count || r.command_count>Commands-position_.command ||
       r.draw_count>Draws-position_.draw) {
      Invalidate(r.frame);return NativePrefixAdmission::Invalid;
    }
    if(count_==Slots || r.command_count>Commands-queued_commands_ ||
       r.draw_count>Draws-queued_draws_) {
      Invalidate(r.frame);return NativePrefixAdmission::Full;
    }
    entries_[(first_+count_)%Slots].emplace(Entry{r,std::move(payload)});
    ++count_;queued_commands_+=r.command_count;queued_draws_+=r.draw_count;
    position_.command+=r.command_count;position_.draw+=r.draw_count;
    return NativePrefixAdmission::Accepted;
  }
  // Tickets may arrive after their command delta was already accepted.
  // Preserve each ticket and its ordering, but batch adjacent labels at the
  // same command prefix into one FIFO entry. A checkpoint is not evidence
  // of GPU completion and never advances Draw/command positions.
  NativePrefixAdmission PushCheckpoint(uint64_t frame,NativeSegmentBoundary mark,Payload&& empty) noexcept {
    auto chronology=chronology_;
    if(!Active(frame) || mark.prefix!=position_.command ||
       !chronology.Append(mark,position_.command,mark.device)) {
      Invalidate(frame);return NativePrefixAdmission::Invalid;
    }
    // Ticket issues commonly arrive in bursts without an intervening
    // Draw delta. Keep their exact order in one bounded FIFO entry instead
    // of spending one of the 128 transport slots per ticket.
    if(count_) {
      auto& tail=entries_[(first_+count_-1u)%Slots];
      if(tail && tail->range.frame==frame && tail->checkpoint &&
         tail->range.command_begin==position_.command &&
         tail->checkpoint_tail_count<tail->checkpoint_tail.size()) {
        tail->checkpoint_tail[tail->checkpoint_tail_count++]=mark;
        chronology_=chronology;return NativePrefixAdmission::Accepted;
      }
    }
    if(count_==Slots) {Invalidate(frame);return NativePrefixAdmission::Full;}
    entries_[(first_+count_)%Slots].emplace(Entry{
        {frame,position_.command,position_.draw,0,0},std::move(empty),mark});
    ++count_;chronology_=chronology;return NativePrefixAdmission::Accepted;
  }
  bool Close(uint64_t frame,uint32_t commands,uint32_t draws) noexcept {
    if(frame!=frame_ || closed_)return false;
    const bool complete=valid_ && commands==position_.command && draws==position_.draw;
    closed_=true;valid_=false;return complete;
  }
  std::optional<Entry> Take() noexcept {
    if(!count_)return {};
    auto& slot=entries_[first_];
    auto result=std::move(slot);
    queued_commands_-=result->range.command_count;queued_draws_-=result->range.draw_count;
    slot.reset();first_=(first_+1)%Slots;--count_;return result;
  }
  bool Empty() const noexcept {return !count_;}
  std::size_t Size() const noexcept {return count_;}
  void Reset() noexcept {
    for(auto& slot:entries_)slot.reset();
    first_=count_=0;queued_commands_=queued_draws_=0;frame_=0;
    position_={};chronology_=NativeSegmentChronology{};valid_=closed_=false;
  }
 private:
  std::array<std::optional<Entry>,Slots> entries_{};
  std::size_t first_=0,count_=0;
  uint32_t queued_commands_=0,queued_draws_=0;
  uint64_t frame_=0;
  NativePrefixPosition position_{};
  NativeSegmentChronology chronology_;
  bool valid_=false,closed_=false;
};
} // namespace hulk::eor::gpu
