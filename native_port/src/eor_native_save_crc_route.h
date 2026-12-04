#pragma once
#include "eor_normalized_name_crc.h"
#include <algorithm>
#include <optional>

namespace hulk::eor {
// Transitional adapter for the four proven direct calls in the USA save
// serializer (0x8230aa70 / 0x8230ab10). Other callers retain their original
// implementation until their live register contracts have been verified.
// Reader(address, output, size) must read exactly size bytes or fail.
// No ownership, guest memory writes or dependencies on PPCContext here.
template<class Reader>
std::optional<uint64_t> NativeSaveCrcRoute(uint32_t method,uint64_t lr,
    uint64_t r3,uint64_t r4,Reader&& read) {
  const bool buffer=method==0x826b45b8u &&
      (lr==0x8230aaf0u || lr==0x8230ab7cu);
  const bool name=method==0x826b46b0u &&
      (lr==0x8230aaa0u || lr==0x8230ab60u);
  if(!buffer && !name)return std::nullopt;
  const auto address=static_cast<uint32_t>(r3);
  if(r3!=address && !(address>=0x80000000u &&
      r3==(0xffffffff00000000ull | address)))return std::nullopt;
  if(buffer) {
    // The original count is decremented as a 32-bit value. Bound native
    // reads to ordinary save buffers; unusual calls stay on the old path.
    if(r4>(16ull<<20) || uint64_t{address}+r4>0x100000000ull)
      return std::nullopt;
    if(!r4)return uint64_t{0};
    if(!address)return std::nullopt;
    Crc32 crc;
    std::array<std::byte,4096> scratch;
    for(uint64_t offset=0;offset<r4;) {
      const auto size=static_cast<size_t>(std::min<uint64_t>(scratch.size(),r4-offset));
      if(!read(static_cast<uint32_t>(address+offset),scratch.data(),size))
        return std::nullopt;
      crc.Update(std::span<const std::byte>(scratch.data(),size));
      offset+=size;
    }
    // PPC srwi/lwzx zero-extend, followed by the 64-bit nor/not.
    return 0xffffffff00000000ull | crc.Value();
  }
  // Both verified BL sites use the original build identifier at 8201bd8c.
  // Read only through its terminator, with no speculative overread.
  if(address!=0x8201bd8cu)return std::nullopt;
  std::array<char,128> text{};
  for(size_t n=0;n<text.size();++n) {
    std::byte value{};
    if(!read(static_cast<uint32_t>(address+n),&value,1))return std::nullopt;
    text[n]=static_cast<char>(std::to_integer<unsigned char>(value));
    if(!text[n])return n ? 0xffffffff00000000ull |
        NormalizedNameCrc(std::string_view(text.data(),n)) : uint64_t{0};
  }
  return std::nullopt;
}
} // namespace hulk::eor
