#pragma once
#include <cstdint>
namespace hulk::eor::shared_anim {
// Logical fields, not an original object layout or a live PPC ABI.
struct OriginalTrackPolicyInput {
    std::uint32_t flags{};
    float weight{};
    bool ownerClaimed{}, owner144Nonzero{}, track206{}, track48{},
        hasResource{}, track209{}, resource180{};
    std::uint8_t channel12{};
};
struct OriginalTrackPolicy {
    float weight{};
    bool ownerClaimed{}, resourcePath{}, channelPath{};
    std::uint32_t lowFlags{}; // Derived even on the null-resource route.
};
// USA 825F4BA8..825F4C70. The resource path is not a sampling operation.
[[nodiscard]] inline OriginalTrackPolicy ResolveOriginalTrackPolicy(
    const OriginalTrackPolicyInput& in) noexcept {
    OriginalTrackPolicy out{in.weight, in.ownerClaimed, false, false, in.flags & 7u};
    if (!out.ownerClaimed && out.weight != 0.0f &&
        (in.track206 || in.hasResource || in.track48) && !(in.flags & 0x900u)) {
        out.weight = 1.0f;
        out.ownerClaimed = true;
    }
    // Null resource branches to 825F560C before the channel decision.
    if (in.hasResource) {
        out.resourcePath = in.owner144Nonzero && out.weight > 0.0f &&
                           in.track209 && in.resource180;
        out.channelPath = out.lowFlags != 0 || in.channel12 != 0;
    }
    return out;
}
// USA 825F5F48..825F5F6C: 32-bit subtraction wraps before comparison.
[[nodiscard]] constexpr std::uint32_t OriginalTrackPreviousToken(
    std::uint32_t currentFrame, std::uint32_t previousFrame,
    std::uint32_t ownerToken) noexcept {
    return currentFrame - previousFrame == 1u ? ownerToken : 0u;
}
} // namespace hulk::eor::shared_anim
