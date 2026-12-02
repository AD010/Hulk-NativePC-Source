#pragma once
#include <atomic>
#include <cstdint>

namespace hulk::display {
// One latest-only Win32 resize request. A ticket accompanies the packed
// physical dimensions in the private window message. An old completion
// cannot acknowledge or cancel a newer request, including the same size.
class NativeResizeRequest {
 public:
  struct Ticket {
    uint32_t generation=0, dimensions=0;
  };
  static constexpr uint32_t Pack(uint32_t width,uint32_t height) noexcept {
    return (width&0xffffu)|((height&0xffffu)<<16u);
  }
  Ticket Begin(uint32_t width,uint32_t height) noexcept {
    auto old=state_.load(std::memory_order_acquire);
    for(;;) {
      auto generation=uint32_t(old>>32u)+1u;
      if(!generation)generation=1u;
      const Ticket request{generation,Pack(width,height)};
      if(state_.compare_exchange_weak(old,Token(request),std::memory_order_acq_rel))
        return request;
    }
  }
  bool Pending(Ticket request) const noexcept {
    return request.generation && request.dimensions!=kIdle &&
        state_.load(std::memory_order_acquire)==Token(request);
  }
  bool PendingSize(uint32_t width,uint32_t height) const noexcept {
    if(width>8192u || height>8192u)return false;
    const auto current=state_.load(std::memory_order_acquire);
    return uint32_t(current>>32u)!=0u && uint32_t(current)==Pack(width,height);
  }
  void Finish(Ticket request) noexcept {
    if(!request.generation || request.dimensions==kIdle)return;
    auto expected=Token(request);
    (void)state_.compare_exchange_strong(expected,Token({request.generation,kIdle}),
        std::memory_order_acq_rel);
  }
  void Reset() noexcept {
    auto old=state_.load(std::memory_order_acquire);
    while(uint32_t(old)!=kIdle && !state_.compare_exchange_weak(old,
        Token({uint32_t(old>>32u),kIdle}),std::memory_order_acq_rel)) {}
  }
 private:
  static constexpr uint32_t kIdle=UINT32_MAX;
  static constexpr uint64_t Token(Ticket request) noexcept {
    return (uint64_t(request.generation)<<32u)|request.dimensions;
  }
  std::atomic<uint64_t> state_{kIdle};
};
} // namespace hulk::display
