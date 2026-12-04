#pragma once
#include <atomic>
#include <cstdint>
namespace hulk::input {
// Shared policy for Win32 raw motion and wheel ingress. The original
// menu can own the pointer independently of the host PC settings page.
constexpr bool QueueGameplayPointerMotion(bool capturing,bool host_menu,bool original_menu) noexcept {
  return capturing && !host_menu && !original_menu;
}
constexpr bool DiscardPointerMotionOnMenuUpdate(bool owns_pointer,bool previously_owned) noexcept {
  return owns_pointer || previously_owned;
}
// Buttons already held when game capture resumes must be released before
// they can become game actions. Each button rearms independently.
class MouseRearm {
 public:
  void OnCapture(uint32_t held) noexcept { blocked_.store(held); }
  void OnRelease(uint32_t button) noexcept { blocked_.fetch_and(~button); }
  // A button held while an original menu owns the pointer must not
  // become a gameplay action when that owner relinquishes it.
  bool Accept(uint32_t button, bool down, bool delivery_allowed=true) noexcept {
    if (!down) { OnRelease(button); return false; }
    if (!delivery_allowed) { blocked_.fetch_or(button); return false; }
    return (blocked_.load() & button) == 0;
  }
 private:
  std::atomic<uint32_t> blocked_{0};
};
}
