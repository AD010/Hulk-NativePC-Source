#pragma once
#include "eor_native_segment_completion.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <type_traits>
#include <utility>

namespace hulk::eor::gpu {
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
  struct Entry {NativePrefixRange range;Payload payload;std::optional<NativeSegmentBoundary> checkpoint{};};
  bool Begin(uint64_t frame) noexcept {
    if(!frame || frame<=frame_ || (frame_ && !closed_))return false;
    frame_=frame;position_={};last_checkpoint_.reset();valid_=true;closed_=false;return true;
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
  // Preserve them as independent FIFO entries without advancing draw or
  // command positions. A checkpoint is not evidence of GPU completion.
  NativePrefixAdmission PushCheckpoint(uint64_t frame,NativeSegmentBoundary mark,Payload&& empty) noexcept {
    if(!Active(frame) || !mark.device || !mark.prefix || mark.prefix!=position_.command) {
      Invalidate(frame);return NativePrefixAdmission::Invalid;
    }
    if(last_checkpoint_) {
      const std::array<NativeSegmentBoundary,2> pair{*last_checkpoint_,mark};
      if(!ValidNativeSegmentBoundaries(pair,position_.command,mark.device)) {
        Invalidate(frame);return NativePrefixAdmission::Invalid;
      }
    }
    if(count_==Slots) {Invalidate(frame);return NativePrefixAdmission::Full;}
    entries_[(first_+count_)%Slots].emplace(Entry{
        {frame,position_.command,position_.draw,0,0},std::move(empty),mark});
    ++count_;last_checkpoint_=mark;return NativePrefixAdmission::Accepted;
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
    position_={};last_checkpoint_.reset();valid_=closed_=false;
  }
 private:
  std::array<std::optional<Entry>,Slots> entries_{};
  std::size_t first_=0,count_=0;
  uint32_t queued_commands_=0,queued_draws_=0;
  uint64_t frame_=0;
  NativePrefixPosition position_{};
  std::optional<NativeSegmentBoundary> last_checkpoint_;
  bool valid_=false,closed_=false;
};
} // namespace hulk::eor::gpu
