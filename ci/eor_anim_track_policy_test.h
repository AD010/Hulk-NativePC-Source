#pragma once
#include "eor_anim_track_policy.h"
#include <cassert>
#include <bit>
inline void TestOriginalAnimationTrackPolicy() {
    using namespace hulk::eor::shared_anim;
    OriginalTrackPolicyInput in{};
    in.weight=-0.0f;in.track206=true;
    auto out=ResolveOriginalTrackPolicy(in);
    assert(std::bit_cast<std::uint32_t>(out.weight)==0x80000000u && !out.ownerClaimed);
    in.weight=-0.5f;in.hasResource=true;in.owner144Nonzero=true;
    in.track209=true;in.resource180=true;in.channel12=1;
    out=ResolveOriginalTrackPolicy(in);
    assert(out.weight==1.f && out.ownerClaimed && out.resourcePath && out.channelPath);
    in.flags=0x900;out=ResolveOriginalTrackPolicy(in);
    assert(out.weight==-0.5f && !out.ownerClaimed && !out.resourcePath && out.channelPath);
    in.weight=0.5f;in.owner144Nonzero=false;out=ResolveOriginalTrackPolicy(in);
    assert(!out.resourcePath && out.channelPath);
    in.owner144Nonzero=true;in.channel12=0;in.flags=0x904;
    out=ResolveOriginalTrackPolicy(in);
    assert(out.resourcePath && out.channelPath && out.lowFlags==4u);
    in.hasResource=false;out=ResolveOriginalTrackPolicy(in);
    assert(!out.resourcePath && !out.channelPath);
    assert(OriginalTrackPreviousToken(0u,0xffffffffu,17u)==17u);
    assert(OriginalTrackPreviousToken(2u,0u,17u)==0u);
    assert(OriginalTrackPreviousToken(1u,1u,17u)==0u);
}
