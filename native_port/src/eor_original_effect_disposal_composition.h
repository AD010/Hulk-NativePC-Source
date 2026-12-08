#pragma once
#include "eor_original_effect_destruction.h"
#include "eor_original_deferred_disposal.h"

namespace hulk::eor::source_fields {
// USA 8261EE60 / 825D2C58. The original deleting component destructor
// restores its base vtable, then releases exactly 160/1 on low-bit flag.
template<class Ops> std::uint32_t DestroyOriginalEffectComponent(std::uint32_t p,std::uint32_t flags,Ops& ops){
  ops.WriteWord(p,0x82063d70u);if(flags&1u)ops.ReleaseVmValue(p,160u,1u);return p;
}
// USA 8261BFE0, guarded by the actual virtual4 identity. Even that
// wrapper rereads virtual0; derived destructor identities must not be
// substituted. Unknown methods remain explicit external services.
template<class Ops> void DeleteOriginalEffectDisposalObject(std::uint32_t method,std::uint32_t p,Ops& ops){
  if(method!=0x8261bfe0u){ops.CallOriginalDisposalDelete(method,p);return;}
  if(!p)return;
  const auto destroy=ops.ReadWord(ops.ReadWord(p));
  if(destroy==0x8261ee60u)(void)DestroyOriginalEffectComponent(p,1u,ops);
  else ops.CallOriginalDisposalDestructor(destroy,p,1u);
}
// These composition APIs remove the queue boundary from the recovered
// destructor and the known component's virtual4 boundary from the queue
// consumer. Actual lock, pool, command dispatcher and all other virtual
// and async services must share the same source domain. No live hook.
template<class Ops> std::uint32_t DestroyOriginalEffectInstanceComposed(std::uint32_t p,std::uint32_t flags,OriginalEffectDestroyScratch s,Ops& ops){
  return DestroyOriginalEffectInstanceWithQueue(p,flags,s,ops,[&](auto manager,auto node){QueueOriginalDeferredDisposal(manager,node,ops);});
}
template<class Ops> void ConsumeOriginalEffectDisposalsComposed(std::uint32_t manager,Ops& ops){
  ConsumeOriginalDeferredDisposalsWithDelete(manager,ops,[&](auto method,auto p){DeleteOriginalEffectDisposalObject(method,p,ops);});
}
} // namespace hulk::eor::source_fields
