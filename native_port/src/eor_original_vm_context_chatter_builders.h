#pragma once
#include "eor_original_vm_context_lookup.h"
#include <bit>
#include <cmath>

namespace hulk::eor::source_fields {
// USA 826BCFE8: shared state, wrapping multiply/add and high-half mask.
// ReadHalf must preserve original big-endian source field semantics.
template<class Ops> std::uint32_t NextOriginalContextChatterRandom(Ops& ops){
  const auto next=ops.ReadWord(0x82e31088u)*0x41c64e6fu+0x303bu;
  ops.WriteWord(0x82e31088u,next);return ops.ReadHalf(0x82e31088u)&32767u;
}
// USA 82242960, called by 824A0B88. Sound service 825DA688 remains
// explicit, with all seven integer arguments and original f1 gain.
// Finite binary32 values, round-to-nearest-even; no fast-math.
template<class Ops> void PlayOriginalContextChatterClip(std::uint32_t clip,std::uint32_t owner,std::uint32_t priority,Ops& ops){
  const auto manager=ops.ReadWord(0x82e67fb8u);if(!manager)return;
  const auto f=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  const auto config=ops.ReadWord(0x82e4f780u);
  const float timer=f(config),zero=f(0x820005a0u);
  if(timer>zero&&!(priority&255u))return;
  const auto channels=ops.ReadWord(0x82e67fdcu);
  if(ops.ReadWord(channels)||ops.ReadWord(channels+4u))return;
  const auto service=ops.ReadWord(0x82e67fb8u);
  const auto gain=ops.ReadWord(0x82000428u);
  ops.CallContextChatterSound(service,clip,owner,0xffffffffu,0u,0u,1u,gain);
  const auto cfg=ops.ReadWord(0x82e4f780u);
  const float hi=f(cfg+8u),lo=f(cfg+4u);
  const auto random=NextOriginalContextChatterRandom(ops);
  const float fraction=static_cast<float>(random)*f(0x8204aa44u);
  const auto output=ops.ReadWord(0x82e4f780u);
  ops.WriteWord(output,std::bit_cast<std::uint32_t>(std::fma(hi-lo,fraction,lo)));
}
// USA 824A0B88. Owner+968 is a tagged table reference. List records
// are 12 bytes; counts precede list addresses by four bytes. Keep every
// repeated resolution. A matched clip list must be nonnull with positive
// signed count (original traps/invalid reads otherwise). The valid-input
// contract excludes corrupt lists; no synthetic fallback for corrupt data.
template<class Ops> void PlayOriginalContextChatter(std::uint32_t owner,std::uint32_t id,Ops& ops){
  const auto priority=static_cast<std::uint32_t>(id==0x001164fbu);
  const auto active=ops.ReadWord(owner+1216u);
  if(active==0u||active>0x7fffffffu||!ResolveOriginalContextTable(owner+968u,ops)||!ops.ReadWord(0x82e67fb8u))return;
  const auto list=ops.ReadWord(ResolveOriginalContextTable(owner+968u,ops)+4u);
  const auto count=list?ops.ReadWord(list-4u):0u;
  if(count==0u||count>0x7fffffffu)return;
  for(std::uint32_t i=0;i<count;++i){
    auto rec=ops.ReadWord(ResolveOriginalContextTable(owner+968u,ops)+4u)+12u*i;
    if(ops.ReadWord(rec+4u)!=id)continue;
    rec=ops.ReadWord(ResolveOriginalContextTable(owner+968u,ops)+4u)+12u*i;
    const auto clips=ops.ReadWord(rec+8u);
    const auto n=clips?ops.ReadWord(clips-4u):0u;
    const auto random=NextOriginalContextChatterRandom(ops);
    // The original signed division traps for invalid count=0; this
    // helper requires a valid positive count before invocation.
    const auto index=random%n;
    rec=ops.ReadWord(ResolveOriginalContextTable(owner+968u,ops)+4u)+12u*i;
    const auto clip=ops.ReadWord(ops.ReadWord(rec+8u)+4u*index);
    PlayOriginalContextChatterClip(clip,owner,priority,ops);return;
  }
}
// Thirteen actual registered records, each takes the first argument word.
template<class Ops> bool TryBuildOriginalContextChatter(std::uint32_t method,std::uint32_t frame,Ops& ops){
  switch(method){
    case 0x823d3e40u:case 0x82189120u:
    case 0x823e9040u:case 0x82119870u:
    case 0x82401440u:case 0x821694b0u:
    case 0x824153e0u:case 0x8216d3b0u:
    case 0x8242b4e0u:case 0x82149650u:
    case 0x82430bf0u:case 0x8213e3b0u:
    case 0x8244b1b0u:case 0x8211a820u:
    case 0x82459de0u:case 0x821671d0u:
    case 0x8245ecd0u:case 0x821249d0u:
    case 0x8246f988u:case 0x821395d0u:
    case 0x82485600u:case 0x82116910u:
    case 0x8248e940u:case 0x8213c420u:
    case 0x8249acc8u:case 0x82163720u:break;
    default:return false;
  }
  const auto owner=ops.ReadWord(frame+12u),args=ops.ReadWord(frame);
  PlayOriginalContextChatter(owner,ops.ReadWord(ops.ReadWord(args)+12u),ops);return true;
}
} // namespace hulk::eor::source_fields
