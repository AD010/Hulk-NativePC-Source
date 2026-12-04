#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace hulk::eor::xdk {
// USA 825F84D0/825F84DC: context+232 stores state_index - 1.
// USA 825F87D0 reads that exact selector when choosing material rows.
// Check at Draw, NOT at the entry hook (the original store is pending).
template<class Read>
bool OriginalLivePassMatches(uint32_t context,uint32_t one_based,
                             Read read,void* base) noexcept {
  if(!context || !one_based || !read || uint64_t(context)+236u>(uint64_t{1}<<32))
    return false;
  std::array<std::byte,4> bytes{};
  if(!read(base,context+232u,bytes.data(),bytes.size()))return false;
  uint32_t current=0;
  for(const auto b:bytes)current=(current<<8u)|std::to_integer<uint8_t>(b);
  return current==one_based-1u;
}
} // namespace hulk::eor::xdk
