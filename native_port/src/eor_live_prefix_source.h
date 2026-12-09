#pragma once
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <utility>

namespace hulk::eor::gpu {
// A complete older Present has priority over the new open prefix, but
// consuming that mailbox must re-arm the accepted immutable prefix even
// when the game is already waiting on its first fence. No retry for a
// sealed/stale source or a different live GPU owner.
enum class LivePrefixStart { Ignore, Record, RetryAfterPresent };
constexpr LivePrefixStart SelectLivePrefixStart(uint64_t prefix,uint64_t active,
    uint64_t producer,uint64_t pending_present,bool retired,bool producer_present,
    bool transport_active=true) noexcept {
  // An accepted prefix does not establish that its transport is still
  // open: a full FIFO or a failed snapshot may have invalidated it.
  // Only the authenticated sealed source may extend that GPU owner.
  if(!prefix || retired || !transport_active)return LivePrefixStart::Ignore;
  if(active)return active==prefix?LivePrefixStart::Record:LivePrefixStart::Ignore;
  if(producer!=prefix || producer_present)return LivePrefixStart::Ignore;
  if(!pending_present)return LivePrefixStart::Record;
  return pending_present<prefix?LivePrefixStart::RetryAfterPresent:LivePrefixStart::Ignore;
}
// A checkpoint labels already assembled commands; it cannot start a
// new epoch. Ignore stale packets without clearing a newer open prefix.
enum class LiveChunkEpoch { Ignore, Continue, Begin };
constexpr LiveChunkEpoch SelectLiveChunkEpoch(uint64_t incoming,uint64_t assembled,
    uint64_t active,bool checkpoint) noexcept {
  if(!incoming || (assembled && incoming<assembled) || (active && incoming!=active))
    return LiveChunkEpoch::Ignore;
  if(incoming==assembled)return LiveChunkEpoch::Continue;
  if(checkpoint)return LiveChunkEpoch::Ignore;
  return LiveChunkEpoch::Begin;
}
// A damaged live checkpoint stream cannot authorize later early signals.
// Keep the already submitted prefix intact. Only the sealed source can
// corroborate it and supply the missing suffix; a new epoch starts fresh.
class LiveCheckpointContinuity final {
 public:
  void Reset() noexcept {blocked_=false;}
  void Block() noexcept {blocked_=true;}
  bool CanSignal() const noexcept {return !blocked_;}
  bool Accept(size_t commands,size_t prefix,uint32_t device,uint32_t expected,
              size_t count,size_t capacity,bool chronological) noexcept {
    if(blocked_ || !prefix || prefix!=commands || !device || device!=expected ||
       count>=capacity || !chronological) {
      Block();return false;
    }
    return true;
  }
 private:
  bool blocked_=false;
};
// Only coalesce source deltas already available during this owner Drain.
// Never wait for future work, cross a source epoch or move a checkpoint
// beyond its prefix. Bound the amount of capture data before admission.
class LivePrefixAdmissionBatch final {
 public:
  static constexpr size_t MaxChunks=8;
  bool Before(uint64_t incoming,bool checkpoint) const noexcept {
    return count_ && (checkpoint || incoming!=frame_ || count_>=MaxChunks);
  }
  bool Append(uint64_t frame) noexcept {
    if(!frame || Before(frame,false))return false;
    frame_=frame;++count_;return true;
  }
  bool Take() noexcept {
    const bool ready=count_!=0;frame_=0;count_=0;return ready;
  }
  uint64_t Frame() const noexcept {return frame_;}
 private:
  uint64_t frame_=0;
  size_t count_=0;
};
// Owner-thread assembly of immutable source deltas. A shared epoch identity
// is minted by FrameCapture, never from a guest address or a GPU fence.
// Completing an epoch does not authorize GPU work or source-ticket signals.
template<class Frame,class Prefix,std::size_t MaxCommands=512,std::size_t MaxDraws=256>
class LivePrefixSource final {
 public:
  template<class Range>
  bool Append(const Range& r,Prefix&& delta) noexcept {
    if(!r.frame || r.frame<sequence_)return false;
    if(r.frame>sequence_) {Reset();sequence_=r.frame;}
    if(rejected_ || !delta.native_prefix_epoch || !r.command_count ||
       r.command_begin!=frame_.commands.size() || r.draw_begin!=frame_.calls.size() ||
       r.command_count!=delta.commands.size() || r.draw_count!=delta.calls.size() ||
       r.draw_count>r.command_count || r.command_count>MaxCommands-frame_.commands.size() ||
       r.draw_count>MaxDraws-frame_.calls.size() ||
       (frame_.native_prefix_epoch && frame_.native_prefix_epoch!=delta.native_prefix_epoch)) {
      Reject();return false;
    }
    try {
      frame_.sequence=r.frame;frame_.native_prefix_epoch=delta.native_prefix_epoch;
      // The first accepted chunk already owns its immutable vectors.
      // Transfer storage wholesale, rather than allocating and moving every
      // captured Draw again. The same holds for the first Draw after a
      // Clear-only prefix. Nonempty vectors keep their exact append order.
      if(frame_.commands.empty())frame_.commands.swap(delta.commands);
      else frame_.commands.insert(frame_.commands.end(),std::make_move_iterator(delta.commands.begin()),
                             std::make_move_iterator(delta.commands.end()));
      if(frame_.calls.empty())frame_.calls.swap(delta.calls);
      else frame_.calls.insert(frame_.calls.end(),std::make_move_iterator(delta.calls.begin()),
                          std::make_move_iterator(delta.calls.end()));
      return true;
    } catch(...) {Reject();return false;}
  }
  const Frame* Source() const noexcept {
    return !rejected_ && frame_.native_prefix_epoch && !frame_.commands.empty()?&frame_:nullptr;
  }
  bool Extends(const Frame& complete) const noexcept {
    const auto* open=Source();
    return open && !complete.dropped && !complete.dropped_commands &&
        complete.sequence==open->sequence && complete.native_prefix_epoch==open->native_prefix_epoch &&
        complete.commands.size()>=open->commands.size() && complete.calls.size()>=open->calls.size();
  }
  void Reject() noexcept {frame_=Frame{};rejected_=true;}
  void Reset() noexcept {frame_=Frame{};sequence_=0;rejected_=false;}
  uint64_t Sequence() const noexcept {return sequence_;}
 private:
  Frame frame_{};
  uint64_t sequence_=0;
  bool rejected_=false;
};
} // namespace hulk::eor::gpu
