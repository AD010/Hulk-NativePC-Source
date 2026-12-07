#pragma once
#include "eor_original_vm_context_range_builders.h"

namespace hulk::eor::source_fields {
// USA 824B38E8. The base radius is captured BEFORE any virtual call.
// Repeat slot408 and slot96 exactly; successful probes require the later
// repeated calls to return live nonnull receivers, as in the original.
// CallContextMeleeRadiusBits returns the binary32 result of virtual slot12.
// Finite binary32 arithmetic, round-to-nearest-even, no fast-math.
template<class Ops> float ReadOriginalContextMeleeRadius(std::uint32_t owner,Ops& ops){
  const auto vt=ops.ReadWord(owner);
  const float base=std::bit_cast<float>(ops.ReadWord(owner+1360u));
  const auto target=[&](){return ops.CallContextMeleeObject(ops.ReadWord(ops.ReadWord(owner)+408u),owner);};
  const auto linked=[&](std::uint32_t p){return ops.CallContextMeleeObject(ops.ReadWord(ops.ReadWord(p)+96u),p);};
  if(!ops.CallContextMeleeObject(ops.ReadWord(vt+408u),owner))return base;
  if(!linked(target()))return base;
  const auto p=linked(target());
  return std::bit_cast<float>(ops.CallContextMeleeRadiusBits(ops.ReadWord(ops.ReadWord(p)+12u),p))+base;
}
// Five catalog records tail-call 824B4F18 via 82140470. Horizontal
// distance is captured before both independent virtual radius queries;
// the original compares against their product, not a cached square.
// The output attribute pointer is loaded after all virtual calls.
template<class Ops> bool TryBuildOriginalContextMelee(std::uint32_t method,std::uint32_t frame,Ops& ops){
  switch(method){
    case 0x824013c8u: case 0x8211da20u:
    case 0x8242b260u: case 0x82178030u:
    case 0x8244b068u: case 0x82156a10u:
    case 0x8245eab0u: case 0x8211dda0u:
    case 0x8246f7e0u: case 0x82132b30u:break;
    default:return false;
  }
  const auto owner=ops.ReadWord(frame+12u);
  const auto target=ReadOriginalContextTargetPosition(owner,ops);
  const float z=std::bit_cast<float>(ops.ReadWord(owner+88u));
  const float x=std::bit_cast<float>(ops.ReadWord(owner+80u));
  const float dz=target.z-z,dx=target.x-x;
  const float distance=std::fma(dx,dx,dz*dz);
  const float first=ReadOriginalContextMeleeRadius(owner,ops);
  const float second=ReadOriginalContextMeleeRadius(owner,ops);
  const auto attr=ops.ReadWord(frame+4u);
  ops.WriteByte(attr+12u,distance<first*second);return true;
}
} // namespace hulk::eor::source_fields
