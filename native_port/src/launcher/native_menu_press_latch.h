#pragma once
#include <atomic>
#include <cstdint>
namespace hulk::input {
// Coalesce first key-down events until the next authorized game input poll.
// Held state remains independently sampled; OR does not manufacture a second
// press when the key is still down. Focus/ownership loss discards pending taps.
class MenuPressLatch {
 public:
  void Queue(uint32_t actions) noexcept { pending_.fetch_or(actions, std::memory_order_relaxed); }
  uint32_t Peek() const noexcept { return pending_.load(std::memory_order_relaxed); }
  uint32_t Take() noexcept { return pending_.exchange(0, std::memory_order_relaxed); }
  void Clear() noexcept { pending_.store(0, std::memory_order_relaxed); }
 private:
  std::atomic<uint32_t> pending_{0};
};
struct MenuPollSnapshot {
  uint32_t actions=0,frontend=0;
  bool pause=false;
  bool TakePause() noexcept { const bool value=pause;pause=false;return value; }
};
// All representations of one physical Win32 event are published together.
// The authorized guest poll takes one snapshot; subsequent arrivals stay queued.
class MenuInputQueue {
 public:
  void Queue(uint32_t actions,uint32_t frontend,bool pause) noexcept {
    const uint64_t bits=uint64_t(actions)|(uint64_t(frontend&0x7fffffffu)<<32)|
        (pause?kPause:0u);
    pending_.fetch_or(bits,std::memory_order_relaxed);
  }
  MenuPollSnapshot Take() noexcept {
    const auto bits=pending_.exchange(0,std::memory_order_relaxed);
    return {uint32_t(bits),uint32_t((bits>>32)&0x7fffffffu),(bits&kPause)!=0};
  }
  void Clear() noexcept {pending_.store(0,std::memory_order_relaxed);}
  void ClearPause() noexcept {pending_.fetch_and(~kPause,std::memory_order_relaxed);}
 private:
  static constexpr uint64_t kPause=uint64_t{1}<<63;
  std::atomic<uint64_t> pending_{0};
};
// Escape is a pause toggle, not a held movement button. The original
// input consumer must observe a neutral Start sample between pulses even
// when two physical presses and their release occur between guest polls.
// Caller serializes Poll/Reset; the Win32 first-down queue is separate.
class PauseKeyPulse {
 public:
  void Reset() noexcept {armed_=held_=pending_=release_sample_=false;}
  // WM_KEYDOWN is already filtered for repeats at the Win32 owner.
  // Do not count an earlier async held sample as a second pause press.
  bool PollMessages(bool allowed,bool queued) noexcept {
    return Poll(allowed,false,queued);
  }
  bool Poll(bool allowed,bool held,bool queued) noexcept {
    if(!allowed){Reset();return false;}
    const bool edge=queued || (armed_ && held && !held_);
    if(!held || queued)armed_=true;
    held_=held;
    pending_=pending_ || edge;
    if(release_sample_){release_sample_=false;return false;}
    if(!pending_)return false;
    pending_=false;release_sample_=true;return true;
  }
 private:
  bool armed_=false,held_=false,pending_=false,release_sample_=false;
};
}
