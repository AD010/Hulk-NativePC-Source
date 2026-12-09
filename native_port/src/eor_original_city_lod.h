#pragma once
// USA EICityBlock::update: original local property output at 8229DF0C.
// The getter leaves the preinitialized 50.0f unchanged when the property
// is missing. This path was not covered by the archived prototype edits.
// Never multiply a successful property read: it may already be extended by
// the existing OBJECTS.ARC read override. Never change object storage.
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace hulk::eor::world {
inline constexpr uint32_t kCityLodGetter=0x825b9fe8u;
inline constexpr uint32_t kCityLodHash=0xe499ed46u;
inline constexpr uint32_t kCityLodReturn=0x8229df0cu;
inline constexpr uint32_t kCityLodDefault=0x42480000u;
inline constexpr size_t kCityLodStackOffset=80;

inline bool CityLodFallbackCall(uint32_t lr,uint32_t stack,uint32_t property,
                               uint32_t output) noexcept {
  return lr==kCityLodReturn && property==kCityLodHash && stack &&
      !(stack&15u) && uint64_t(stack)+kCityLodStackOffset==output &&
      uint64_t(output)+4u<=0x100000000ull;
}
template<class Read> bool VerifyCityLodFallbackSource(Read&& read) noexcept {
  // Complete getter through blr; the two city-block branches and the
  // original expansion factors verified against the mapped USA PE.
  const auto pin=[&](uint32_t addr,size_t count,uint64_t expected) noexcept {
    std::array<std::byte,140> bytes{};
    if(count>bytes.size() || !read(addr,bytes.data(),count))return false;
    uint64_t h=0xcbf29ce484222325ull;
    for(size_t i=0;i<count;++i)h=(h^std::to_integer<uint8_t>(bytes[i]))*0x100000001b3ull;
    return h==expected;
  };
  const auto word=[&](uint32_t addr,uint32_t expected) noexcept {
    std::array<std::byte,4> bytes{};
    if(!read(addr,bytes.data(),bytes.size()))return false;
    uint32_t value=0;
    for(auto byte:bytes)value=(value<<8)|std::to_integer<uint8_t>(byte);
    return value==expected;
  };
  return pin(kCityLodGetter,0x5c,0x141d9c3af97d4821ull) &&
      pin(0x8229def0u,0x8c,0x9279911c1b4a88eeull) &&
      pin(0x8229dfccu,0x54,0x56bd97c2d83b1bebull) &&
      word(0x82002ac4u,kCityLodDefault) &&
      word(0x820024f4u,0x3fc00000u) && word(0x82001228u,0x40000000u);
}
inline std::optional<uint32_t> ScaleCityLodFallback(uint32_t getter_result,
    uint32_t original_bits,double multiplier) noexcept {
  if(getter_result!=0 || original_bits!=kCityLodDefault ||
      !std::isfinite(multiplier) || multiplier<=1.0 || multiplier>5.0)return {};
  // Match source binary32 multiplication, not double arithmetic on bounds.
  return std::bit_cast<uint32_t>(50.0f*static_cast<float>(multiplier));
}
} // namespace hulk::eor::world
