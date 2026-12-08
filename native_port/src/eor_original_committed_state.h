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
// Keep a genuine StateEnter retry authoritative. A pre-call observation
// may replace a stale witness or a different speculative request, never
// downgrade a live committed-entry candidate.
inline constexpr bool OriginalSettingsRequestMayBeQueued(
    bool source_owner_matched,std::optional<std::uint32_t> requested,
    bool installed,bool same_live_pending,
    std::optional<std::uint32_t> pending_state) noexcept {
  return source_owner_matched && requested && *requested!=0u && !installed &&
         (!same_live_pending || (pending_state && *pending_state!=*requested));
}
// A real StateEnter removes the speculative request requirement. A
// later pre-call state_r observation must not downgrade that evidence.
inline void MergeOriginalStateRecoveryRequirement(std::optional<std::uint32_t>& existing,
    std::optional<std::uint32_t> incoming) noexcept {
  if(!incoming)existing.reset();
}
} // namespace hulk::eor::source_fields
