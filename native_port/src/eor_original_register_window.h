#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace hulk::eor::xdk {
// Immutable, checked snapshot of a contiguous original device-shadow
// range. The caller owns the actual ABI offsets and fallback reads.
// Never expose bytes from a failed or previous capture.
template<uint32_t Begin,uint32_t End>
class OriginalRegisterReadWindow final {
  static_assert(End>Begin);
 public:
  using Reader=bool (*)(void*,uint32_t,std::byte*,size_t) noexcept;
  static constexpr size_t Size=End-Begin;
  bool Capture(uint32_t device,Reader reader,void* state) noexcept {
    ready_=false;
    if(!device || !reader || uint64_t(device)+End>uint64_t(UINT32_MAX)+1u)return false;
    base_=device+Begin;
    ready_=reader(state,base_,bytes_.data(),Size);
    return ready_;
  }
  static bool Read(void* state,uint32_t address,std::byte* output,size_t size) noexcept {
    if(!state || !output || !size)return false;
    const auto& window=*static_cast<const OriginalRegisterReadWindow*>(state);
    if(!window.ready_ || address<window.base_)return false;
    const auto offset=size_t(address-window.base_);
    if(offset>Size || size>Size-offset)return false;
    std::memcpy(output,window.bytes_.data()+offset,size);
    return true;
  }
 private:
  std::array<std::byte,Size> bytes_;
  uint32_t base_=0;
  bool ready_=false;
};
} // namespace hulk::eor::xdk
