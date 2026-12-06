#pragma once
#include <cstdint>
#include <optional>

namespace hulk::eor::source_fields {
// Read-only confirmation of the state written by USA 825BB514.
// Unlike the logical current-state leaf, absent resource is NOT proof
// of a committed zero state. Caller separately authenticates owner.
template<class ReadWord> std::optional<std::uint32_t> ReadOriginalCommittedState(
    std::uint32_t owner,ReadWord&& read) {
  if(!owner || std::uint64_t(owner)+124u>0xfffffffcu)return {};
  const auto resource=read(owner+124u);
  if(!resource || !*resource || std::uint64_t(*resource)+24u>0xfffffffcu)return {};
  return read(*resource+24u);
}
// A real StateEnter removes the speculative request requirement. A
// later pre-call state_r observation must not downgrade that evidence.
inline void MergeOriginalStateRecoveryRequirement(std::optional<std::uint32_t>& existing,
    std::optional<std::uint32_t> incoming) noexcept {
  if(!incoming)existing.reset();
}
} // namespace hulk::eor::source_fields
