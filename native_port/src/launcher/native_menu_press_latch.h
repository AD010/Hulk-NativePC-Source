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
  uint32_t Take() noexcept { return pending_.exchange(0, std::memory_order_relaxed); }
  void Clear() noexcept { pending_.store(0, std::memory_order_relaxed); }
 private:
  std::atomic<uint32_t> pending_{0};
};
}
