#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace hulk::eor::xdk::memory {
// Map a bounded original 32-bit source address span into the current
// Windows process reservation. The high segment skips one 4 KiB page.
struct GuestMemoryPart {uintptr_t address=0;size_t size=0;};
struct GuestMemoryRange {std::array<GuestMemoryPart,2> parts{};size_t count=0;};
inline std::optional<GuestMemoryRange> PlanGuestMemoryRange(
    uintptr_t base,uint32_t guest,size_t size) noexcept {
  constexpr uint64_t limit=uint64_t{1}<<32;
  constexpr uint64_t split=0xe0000000u;
  if(!base||!size||uint64_t(size)>limit-guest)return {};
  const uint64_t end=uint64_t(guest)+size;
  GuestMemoryRange out;
  const auto add=[&](uint64_t first,uint64_t last) noexcept {
    const uint64_t offset=first+(first>=split?4096u:0u);
    const uint64_t count=last-first;
    if(offset>UINTPTR_MAX-base||count>UINTPTR_MAX-(base+uintptr_t(offset)))
      return false;
    out.parts[out.count++]={base+uintptr_t(offset),size_t(count)};
    return true;
  };
  if(guest<split&&end>split) {
    if(!add(guest,split)||!add(split,end))return {};
  } else if(!add(guest,end))return {};
  return out;
}
constexpr uint32_t BigEndianWordForLittleHost(uint32_t value) noexcept {
  return ((value&0xff000000u)>>24)|((value&0x00ff0000u)>>8)|
      ((value&0x0000ff00u)<<8)|((value&0x000000ffu)<<24);
}
}
