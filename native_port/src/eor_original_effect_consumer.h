#pragma once
#include "eor_original_effect_scheduler.h"

namespace hulk::eor::source_fields {
// USA 822E1418. The producer-side list contains handle addresses.
// Only unlink the first matching node; do not destroy its payload.
template<class Ops> void UntrackOriginalEffectHandle(std::uint32_t handle,Ops& ops){
  constexpr std::uint32_t list=0x82e52e7cu;
  for(auto n=ops.ReadWord(list);n;n=ops.ReadWord(n+8u)){
    if(ops.ReadWord(n)==handle){RemoveOriginalScriptFrame(list,n,ops);return;}
  }
}
// USA 822E1450. Distinct consumer-side list of owned handle records.
// Nonzero payloads in this list must refer to live 40-byte records.
template<class Ops> std::uint32_t FindOriginalEffectConsumer(std::uint32_t id,Ops& ops){
  for(auto n=ops.ReadWord(0x82e52e78u);n;n=ops.ReadWord(n+8u)){
    const auto p=ops.ReadWord(n);if(ops.ReadWord(p+8u)==id)return p;
  }
  return 0u;
}
// USA 821891F0 -> 822E4590, deleting destructor for the 40-byte
// consumer record; not the 12-byte producer handle destructor.
template<class Ops> std::uint32_t DeleteOriginalEffectConsumer(std::uint32_t p,std::uint32_t flags,Ops& ops){
  ops.WriteWord(p,0x820173bcu);ops.ResetOwnerReference(p+4u);
  if(flags&1u)ops.ReleaseVmValue(p,40u,40u);
  return p;
}
// USA 822E1488. Destroy only the first record matching this ID.
template<class Ops> void RemoveOriginalEffectConsumer(std::uint32_t id,Ops& ops){
  constexpr std::uint32_t list=0x82e52e78u;
  for(auto n=ops.ReadWord(list);n;n=ops.ReadWord(n+8u)){
    const auto p=ops.ReadWord(n);
    if(ops.ReadWord(p+8u)==id){DeleteOriginalEffectConsumer(p,1u,ops);RemoveOriginalScriptFrame(list,n,ops);return;}
  }
}
// USA 822E13B0. Capture tail before clearing the consumer enable byte;
// preserve the previous node before destruction/unlink. Null payloads
// are allowed on this teardown path only. Registry callbacks are sync.
template<class Ops> void ClearOriginalEffectConsumers(Ops& ops){
  constexpr std::uint32_t list=0x82e52e78u;
  auto n=ops.ReadWord(list);ops.WriteByte(0x82e52e6cu,0u);
  while(n){const auto p=ops.ReadWord(n),prev=ops.ReadWord(n+8u);if(p)DeleteOriginalEffectConsumer(p,1u,ops);RemoveOriginalScriptFrame(list,n,ops);n=prev;}
}
// USA 8261CA38. Clear bit7 and decrement the shared active count only
// when previously set; set bit2, preserve current time, zero emitters.
template<class Ops> void PauseOriginalEffectInstance(std::uint32_t p,Ops& ops){
  if(const auto flags=ops.ReadByte(p+192u);flags&128u){ops.WriteByte(p+192u,flags&127u);ops.WriteWord(0x82e77c38u,ops.ReadWord(0x82e77c38u)-1u);}
  const auto flags=ops.ReadByte(p+192u),time=ops.ReadWord(p+204u),list=ops.ReadWord(p+224u);
  ops.WriteWord(p+208u,time);ops.WriteByte(p+192u,flags|4u);
  if(auto n=ops.ReadWord(list)){const auto zero=ops.ReadWord(0x820005a0u);do{ops.WriteWord(n+68u,zero);n=ops.ReadWord(n+12u);}while(n);}
}
// USA 8261C510. Set bit7/count once, zero time and clear bit2.
template<class Ops> void ResumeOriginalEffectInstance(std::uint32_t p,Ops& ops){
  if(const auto flags=ops.ReadByte(p+192u);!(flags&128u)){
    const auto count=ops.ReadWord(0x82e77c38u);ops.WriteByte(p+192u,flags|128u);ops.WriteWord(0x82e77c38u,count+1u);
  }
  const auto flags=ops.ReadByte(p+192u),zero=ops.ReadWord(0x820005a0u);ops.WriteWord(p+208u,zero);ops.WriteByte(p+192u,flags&251u);
}
// USA 8261C1B0 specialized to the two Boolean arguments at 822E4AA0.
// Preserve ordering of the byte store before the global count read.
template<class Ops> void SetOriginalEffectActive(std::uint32_t p,bool active,Ops& ops){
  const auto flags=ops.ReadByte(p+192u);if((flags>>7u)==static_cast<unsigned>(active))return;
  ops.WriteByte(p+192u,(flags&127u)|(active?128u:0u));
  ops.WriteWord(0x82e77c38u,ops.ReadWord(0x82e77c38u)+(active?1u:0xffffffffu));
}
// USA 822E49E0 (82146460), jump table 82017320, all nine cases.
// A command does not own the consumer record; codes 1/9 remove it via
// a second lookup (reload the ID from command after the state update).
// Caller owns queue traversal and command destruction. Virtual244 is
// the sole remaining game service in this command body.
template<class Ops> void ExecuteOriginalEffectControl(std::uint32_t command,Ops& ops){
  if(!ops.ReadByte(0x82e52e6cu))return;
  auto n=ops.ReadWord(0x82e52e78u);if(!n)return;
  const auto id=ops.ReadWord(command+4u);std::uint32_t record=0u;
  do{const auto p=ops.ReadWord(n);if(ops.ReadWord(p+8u)==id){record=p;break;}n=ops.ReadWord(n+8u);}while(n);
  if(!record)return;
  const auto p=ops.ReadWord(record+4u);if(!p)return;
  switch(ops.ReadByte(command+12u)){
    case 1u:StopOriginalEffectInstance(p,ops);break;
    case 2u:PauseOriginalEffectInstance(p,ops);return;
    case 3u:ResumeOriginalEffectInstance(p,ops);return;
    case 4u:SetOriginalEffectActive(p,true,ops);return;
    case 5u:SetOriginalEffectActive(p,false,ops);return;
    case 6u:ops.WriteByte(p+192u,ops.ReadByte(p+192u)|32u);return;
    case 7u:ops.WriteByte(p+192u,ops.ReadByte(p+192u)&223u);return;
    case 8u:ops.CallEffectControlVirtual(ops.ReadWord(ops.ReadWord(p)+244u),p);return;
    case 9u:ops.WriteByte(p+192u,ops.ReadByte(p+192u)|32u);break;
    default:return;
  }
  RemoveOriginalEffectConsumer(ops.ReadWord(command+4u),ops);
}
} // namespace hulk::eor::source_fields
