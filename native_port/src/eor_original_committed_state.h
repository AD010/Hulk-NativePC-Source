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
// Shared SinglePlayer state from both original PC and USA Xbox scripts.
// A still-live FrontendMenu object can also own non-title states.
inline constexpr std::uint32_t kOriginalSinglePlayerFrontendState=0x1697a118u;
inline constexpr bool OriginalFrontendExitStateAllowed(
    std::optional<std::uint32_t> committed) noexcept {
  return committed && *committed==kOriginalSinglePlayerFrontendState;
}
// A pending state_r request is not an accepted StateEnter. Never install
// settings into a different state, even if its object and resource survive.
inline constexpr bool OriginalSettingsRecoveryStateAllowed(
    std::optional<std::uint32_t> required,
    std::optional<std::uint32_t> committed) noexcept {
  return !required || (committed && *committed==*required);
}
// A missed Settings StateEnter may be recovered only from the original
// authenticated interpreter owner while its *committed* state already
// matches the requested state. This is not permission to synthesize a VM
// transition, create an arbitrary widget, or steal a title-menu input.
inline constexpr bool OriginalActiveSettingsRecoveryAllowed(
    bool live_owner_matched,bool enabled,
    std::optional<std::uint32_t> requested,
    std::optional<std::uint32_t> committed,
    bool installed) noexcept {
  return live_owner_matched && enabled && !installed &&
      requested && *requested!=0u && committed && *committed==*requested;
}
// A real StateEnter removes the speculative request requirement. A
// later pre-call state_r observation must not downgrade that evidence.
inline void MergeOriginalStateRecoveryRequirement(std::optional<std::uint32_t>& existing,
    std::optional<std::uint32_t> incoming) noexcept {
  if(!incoming)existing.reset();
}
} // namespace hulk::eor::source_fields
