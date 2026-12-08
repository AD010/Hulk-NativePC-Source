#pragma once
#include "eor_original_vm_context_attack_builders.h"
#include "eor_original_vm_context_chatter_builders.h"

namespace hulk::eor::source_fields {
// USA 82455EC8, with actual target resolver and normalization.
// The timer is tested by the wrapper, not this helper. Finite binary32
// inputs and intermediates, RN-even, no implicit FMA contraction.
template<class Ops> bool CanOriginalIroncladAttack(std::uint32_t owner,Ops& ops){
  const auto f=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  const float fx=f(owner+64u),fy=f(owner+68u),fz=f(owner+72u);
  const auto pos=ReadOriginalContextTargetPosition(owner,ops);
  const float x=f(owner+80u),z=f(owner+88u),y=f(owner+84u);
  float dx=pos.x-x,dy=pos.y-y,dz=pos.z-z;
  const float zero=f(0x820005a0u);
  const float length=std::sqrt(std::fma(dz,dz,std::fma(dx,dx,dy*dy)));
  if(length!=zero){const float scale=f(0x82000428u)/length;dx*=scale;dy*=scale;dz*=scale;}
  const float threshold=f(owner+1384u);
  return std::fma(dx,fx,std::fma(dz,fz,dy*fy))>threshold;
}
// USA 824859F0. Successful target with no linked slot92 object returns
// true without consuming RNG or reading config. Otherwise use the exact
// shared 826BCFA0 stream (same state/step as integer 826BCFE8).
template<class Ops> bool ShouldOriginalVaporUseProjectile(std::uint32_t owner,Ops& ops){
  using U=std::uint32_t;
  const auto call=[&](U p,U slot){return ops.CallContextAttackWord(ops.ReadWord(ops.ReadWord(p)+slot),p);};
  if(call(owner,408u)&&!call(call(owner,408u),92u))return true;
  const float threshold=std::bit_cast<float>(ops.ReadWord(ResolveOriginalContextTable(owner+1568u,ops)+140u));
  const auto random=NextOriginalContextChatterRandom(ops);
  const float scale=std::bit_cast<float>(ops.ReadWord(0x8204aa44u));
  return threshold>static_cast<float>(random)*scale;
}
template<class Ops> bool TryBuildOriginalContextCombatExtra(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  switch(method){
    case 0x82459be0u:case 0x8211a8d0u:{
      const auto owner=ops.ReadWord(frame+12u);
      const float zero=std::bit_cast<float>(ops.ReadWord(0x820005a0u));
      const float timer=std::bit_cast<float>(ops.ReadWord(owner+1368u));
      const auto attr=ops.ReadWord(frame+4u);
      ops.WriteByte(attr+12u,!(timer>zero)&&CanOriginalIroncladAttack(owner,ops));return true;
    }
    case 0x8245eb48u:case 0x8214ab80u:
      if constexpr(requires(U a){ops.CallContextAttackWord(a,a);}){
        const auto owner=ops.ReadWord(frame+12u),attr=ops.ReadWord(frame+4u);
        ops.WriteByte(attr+12u,CanOriginalContextBeginAttack(owner,ops));return true;
      }else return false;
    case 0x824859f0u:case 0x82144a40u:
      if constexpr(requires(U a){ops.CallContextAttackWord(a,a);ops.WriteWord(a,a);ops.ReadHalf(a);}){
        const auto owner=ops.ReadWord(frame+12u);
        const bool result=ShouldOriginalVaporUseProjectile(owner,ops);
        ops.WriteByte(ops.ReadWord(frame+4u)+12u,result);return true;
      }else return false;
    default:return false;
  }
}
} // namespace hulk::eor::source_fields
