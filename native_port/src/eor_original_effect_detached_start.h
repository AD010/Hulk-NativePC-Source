#pragma once
#include "eor_original_effect_scheduler.h"

namespace hulk::eor::source_fields {
// USA 822E23C0: same initialization and aligned clear as 822E3A88,
// but a different command class. Preserve the original first vtable write.
template<class Ops> void InitializeOriginalDetachedEffectCommand(std::uint32_t p,Ops& ops){
  const auto zero=ops.ReadWord(0x820005a0u),one=ops.ReadWord(0x82000428u);
  ops.WriteWord(p,0x820173c0u);ops.WriteWord(p+8u,0u);ops.WriteWord(p+4u,0u);
  const auto q=p+12u;
  ops.WriteWord(q,0u);ops.WriteWord(q+4u,0u);
  for(auto offset:{16u,12u,8u})ops.WriteWord(q+offset,zero);
  for(auto offset:{20u,24u,28u})ops.WriteWord(q+offset,ops.ReadWord(0x82e3109cu+offset-20u));
  ops.WriteWord(q+32u,0u);ops.WriteWord(q+44u,one);ops.WriteWord(q+36u,0u);ops.WriteWord(q+40u,0xffffffffu);
  ops.WriteByte(q+48u,1u);ops.WriteByte(q+49u,0u);ops.WriteByte(q+50u,0u);
  for(std::uint32_t i=0;i<64u;i+=4u)ops.WriteWord(q+i,0u);
}
// USA 822E0BE0. 822E2C50 has the same ordered source accesses as
// 822E1C90. No sequence increment, producer handle registration or
// consumer record creation occurs in this producer. The local creation
// service (8261E1D0) owns the effect. Queue owns the 76/23 command.
// Original successful command allocation and live manager preconditions.
template<class Ops> bool StartOriginalDetachedEffect(std::uint32_t request,Ops& ops){
  if(!ops.ReadWord(request)||!ops.CreateOriginalEffect(request))return false;
  if(ops.ReadWord(0x82e5aa94u)){
    const auto p=ops.AllocateVmValue(76u,23u);
    if(p)InitializeOriginalDetachedEffectCommand(p,ops);
    PopulateOriginalEffectStartCommand(p,request,ops);
    PrependOriginalScriptFrame(ops.ReadWord(0x82e5aa94u)+4u,p,ops);
  }
  return true;
}
} // namespace hulk::eor::source_fields
