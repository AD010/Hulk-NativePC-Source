#pragma once
#include <atomic>
#include <cstdint>
namespace hulk::input {
// Buttons already held when game capture resumes must be released before
// they can become game actions. Each button rearms independently.
class MouseRearm {
 public:
  void OnCapture(uint32_t held) noexcept { blocked_.store(held); }
  void OnRelease(uint32_t button) noexcept { blocked_.fetch_and(~button); }
  bool Accept(uint32_t button, bool down) noexcept {
    if (!down) { OnRelease(button); return false; }
    return (blocked_.load() & button) == 0;
  }
 private:
  std::atomic<uint32_t> blocked_{0};
};
}
