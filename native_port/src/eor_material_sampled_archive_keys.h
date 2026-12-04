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
// A slot absent from the pass's sampler STATE-write list can still
// be sampled using inherited state. Require both the actual original
// shader's sampled-slot metadata and the live captured fetch register
// for that inherited slot. Merely seeing a nonzero object is not enough.
// This is a presence/provenance check, not a complete texture binding.
inline constexpr bool OriginalSampledPixelBindingsPresent(
    uint16_t requested,uint16_t state_writes,uint16_t shader_sampled,
    uint16_t valid_fetch,const std::array<uint32_t,16>& live_objects) noexcept {
  const auto inherited=static_cast<uint16_t>(requested&~state_writes);
  if((inherited&~shader_sampled) || (inherited&~valid_fetch))return false;
  for(uint32_t slot=0;slot<16u;++slot)
    if((requested&(1u<<slot)) && !live_objects[slot])return false;
  return true;
}
} // namespace hulk::eor::xdk
