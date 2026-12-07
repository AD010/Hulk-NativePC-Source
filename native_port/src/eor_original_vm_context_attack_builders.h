#pragma once
#include "eor_original_vm_context_range_builders.h"

namespace hulk::eor::source_fields {
// USA 824B51B0, nested normalization 821B8C28. Word-returning virtual
// calls are explicit boundaries; successful repeated probes require live
// receivers. Finite binary32 values/intermediates and round-to-nearest-even.
template<class Ops> bool CanOriginalContextBeginAttack(std::uint32_t owner,Ops& ops){
  const auto target=[&](){return ops.CallContextAttackWord(ops.ReadWord(ops.ReadWord(owner)+408u),owner);};
  const auto linked=[&](std::uint32_t p){return ops.CallContextAttackWord(ops.ReadWord(ops.ReadWord(p)+96u),p);};
  if(target()&&linked(target())){
    const auto p=linked(target());
    if(ops.CallContextAttackWord(ops.ReadWord(ops.ReadWord(p)+4u),p)&255u)return false;
  }
  const auto f=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  const float timer=f(owner+1408u),zero=f(0x820005a0u);
  if(timer>zero)return false;
  const float forward_x=f(owner+64u),forward_y=f(owner+68u),forward_z=f(owner+72u);
  const auto pos=ReadOriginalContextTargetPosition(owner,ops);
  const float x=f(owner+80u),z=f(owner+88u),y=f(owner+84u);
  float dx=pos.x-x,dy=pos.y-y,dz=pos.z-z;
  const float normalization_zero=f(0x820005a0u);
  const float length=std::sqrt(std::fma(dz,dz,std::fma(dx,dx,dy*dy)));
  if(length!=normalization_zero){const float scale=f(0x82000428u)/length;dx*=scale;dy*=scale;dz*=scale;}
  const float threshold=f(owner+1372u);
  return std::fma(dx,forward_x,std::fma(dz,forward_z,dy*forward_y))>threshold;
}
// USA 8249F330. The out word is the private float scratch at the caller;
// the explicit virtual slot24 boundary receives it by reference. Return
// the full original r3; callers inspect only the low byte.
template<class Ops> std::uint32_t QueryOriginalContextAttackConstraint(std::uint32_t owner,std::uint32_t& out,std::uint32_t kind,Ops& ops){
  const auto linked=[&](std::uint32_t p){return ops.CallContextAttackWord(ops.ReadWord(ops.ReadWord(p)+96u),p);};
  const auto p=ops.ReadWord(owner+388u);if(!p)return 0u;
  if(!linked(p))return 1u;
  const auto q=linked(ops.ReadWord(owner+388u));
  const auto flags=ops.CallContextAttackWord(ops.ReadWord(ops.ReadWord(q)+8u),q);
  if(flags&ops.ReadWord(owner+736u))return 0u;
  const auto r=linked(ops.ReadWord(owner+388u));
  return ops.CallContextAttackConstraint(ops.ReadWord(ops.ReadWord(r)+24u),r,out,kind);
}
// USA 824B5330: rejected constraint (low byte zero) publishes the
// returned delay; a successful constraint does not touch the timer.
template<class Ops> std::uint32_t QueryOriginalContextAttackReady(std::uint32_t owner,std::uint32_t kind,Ops& ops){
  if(!CanOriginalContextBeginAttack(owner,ops))return 0u;
  auto delay=ops.ReadWord(0x820005a0u);
  const auto result=QueryOriginalContextAttackConstraint(owner,delay,kind,ops);
  if(!(result&255u))ops.WriteWord(owner+1408u,delay);
  return result;
}
// Four catalog records share 824B53A8. Result pointer is captured before
// decoding the argument byte and before invoking the readiness chain.
template<class Ops> bool TryBuildOriginalContextAttack(std::uint32_t method,std::uint32_t frame,Ops& ops){
  switch(method){
    case 0x824013e0u: case 0x82119ff0u:
    case 0x8244b080u: case 0x82165850u:
    case 0x8245eb40u: case 0x8217aa10u:
    case 0x8246f7e8u: case 0x821382b0u:break;
    default:return false;
  }
  const auto args=ops.ReadWord(frame);
  const auto owner=ops.ReadWord(frame+12u),attr=ops.ReadWord(frame+4u);
  const auto kind=ops.ReadByte(ops.ReadWord(args)+12u);
  ops.WriteByte(attr+12u,QueryOriginalContextAttackReady(owner,kind,ops)&255u);return true;
}
} // namespace hulk::eor::source_fields
