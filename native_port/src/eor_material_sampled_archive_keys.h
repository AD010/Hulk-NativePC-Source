#pragma once
#include <array>
#include <cstdint>
#include <optional>

namespace hulk::eor::xdk {
// A source shader's sampled slots, not the state-write records from
// USA 825F84C0, define the set of required archive texture identities.
// This helper only forms a complete archive PREFETCH key. It never
// verifies shader, geometry or live resource ownership on its own.
struct OriginalSampledArchiveKeys {
  std::array<uint32_t,16> keys{};
  uint16_t mask=0;
};
inline std::optional<OriginalSampledArchiveKeys> SelectOriginalSampledArchiveKeys(
    const std::array<uint32_t,16>& live_keys,uint16_t sampled_slots) noexcept {
  if(!sampled_slots)return {};
  OriginalSampledArchiveKeys result{};
  result.mask=sampled_slots;
  for(uint32_t slot=0;slot<16u;++slot) {
    if(!(sampled_slots&(1u<<slot)))continue;
    if(!live_keys[slot])return {};
    result.keys[slot]=live_keys[slot];
  }
  return result;
}
} // namespace hulk::eor::xdk
