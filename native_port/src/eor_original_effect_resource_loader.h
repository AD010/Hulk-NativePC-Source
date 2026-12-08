#pragma once
#include "eor_original_civilian_constructor.h"
#include "eor_original_world_registration.h"

namespace hulk::eor::source_fields {
// USA 82659E60/82654618/825D2C68. The original reads the manager
// global even though 82659E60 only consumes the emitter argument.
// Deferred destruction service 825DC640 owns the actual lifetime.
template<class Ops,class Queue> void DisposeOriginalEffectEmitterWithQueue(std::uint32_t node,Ops& ops,Queue queue){
  (void)ops.ReadWord(0x82e7a360u);
  if(ops.ReadWord(node+32u)!=0xffffffffu)ops.ReleaseOriginalEmitterHandle(node+32u);
  ops.CallOriginalEmitterDestroy(ops.ReadWord(ops.ReadWord(node)+12u),node);
  ops.WriteByte(node+4u,1u);
  queue(ops.ReadWord(0x82e680c0u),node);
}
template<class Ops> void DisposeOriginalEffectEmitter(std::uint32_t node,Ops& ops){
  DisposeOriginalEffectEmitterWithQueue(node,ops,[&](auto manager,auto p){ops.QueueOriginalEmitterDestruction(manager,p);});
}
// USA 826C3760. Remove one node from the temporary queue, not the
// emitter itself. The queue nodes are allocated from the original pool.
template<class Ops> void RemoveOriginalEmitterQueueNode(std::uint32_t list,std::uint32_t n,Ops& ops){
  const auto next=ops.ReadWord(n+8u),prev=ops.ReadWord(n+4u);
  if(next)ops.WriteWord(next+4u,prev);else ops.WriteWord(ops.ReadWord(list)+4u,prev);
  if(ops.ReadWord(list)==n)ops.WriteWord(list,next);else ops.WriteWord(prev+8u,next);
  ops.ReleaseVmValue(n,12u,12u);
}
// USA 826C3A30. Reverse destruction of remaining queue nodes.
template<class Ops> void ClearOriginalEmitterQueue(std::uint32_t list,Ops& ops){
  const auto head=ops.ReadWord(list);
  for(auto n=head?ops.ReadWord(head+4u):0u;n;){const auto prev=n==ops.ReadWord(list)?0u:ops.ReadWord(n+4u);ops.ReleaseVmValue(n,12u,12u);n=prev;}
  ops.WriteWord(list,0u);
}
// USA 8261C150. Virtual0 receives zero, and may update +228 before
// the original reloads the allocation pointer for release.
template<class Ops> void ClearOriginalEffectAnimation(std::uint32_t p,Ops& ops){
  if(const auto a=ops.ReadWord(p+228u)){
    ops.CallOriginalEffectAnimationDestroy(ops.ReadWord(ops.ReadWord(a)),a,0u);
    ops.ReleaseVmValue(ops.ReadWord(p+228u),164u,5u);
  }
  ops.WriteWord(p+228u,0u);
}
// USA 8261DDE0. Scratch holds two independent 4-byte queue heads.
// Valid emitter links, nonnull list head storage, eventual progress of
// deferred dependencies (as in original) and successful animation
// allocation when needed are required. Resource manager and three
// animation configuration operations are explicit original services.
// Node OOM preserves the original behavior: no invented retry/free.
template<class Ops,class Queue> void LoadOriginalEffectResourceWithQueue(std::uint32_t p,std::uint32_t id,std::uint32_t scratch,Ops& ops,Queue queue){
  using U=std::uint32_t;
  const auto list=ops.ReadWord(p+224u);ops.WriteWord(scratch,0u);ops.WriteWord(scratch+4u,0u);
  for(auto n=ops.ReadWord(list);n;){
    const auto dependency=ops.ReadWord(n+64u),next=ops.ReadWord(n+12u),prev=ops.ReadWord(n+8u),head=ops.ReadWord(p+224u);
    if(next)ops.WriteWord(next+8u,prev);else ops.WriteWord(ops.ReadWord(head)+8u,prev);
    if(ops.ReadWord(head)==n)ops.WriteWord(head,next);else ops.WriteWord(prev+12u,next);
    if(!dependency)DisposeOriginalEffectEmitterWithQueue(n,ops,queue);else QueueOriginalWorldActivation(scratch,n,ops);
    n=next;
  }
  U from=scratch,to=scratch+4u;
  for(;;){
    for(auto q=ops.ReadWord(from);q;){
      const auto n=ops.ReadWord(q),next=ops.ReadWord(q+8u);
      if(!ops.ReadWord(n+64u))DisposeOriginalEffectEmitterWithQueue(n,ops,queue);else QueueOriginalWorldActivation(to,n,ops);
      RemoveOriginalEmitterQueueNode(from,q,ops);q=next;
    }
    if(!ops.ReadWord(to))break;
    const auto old=from;from=to;to=old;
  }
  ClearOriginalEmitterQueue(scratch+4u,ops);ClearOriginalEmitterQueue(scratch,ops);
  if(const auto old=ops.ReadWord(p+220u)){ops.ReleaseOriginalEffectResource(old);ops.WriteWord(p+220u,0u);}
  ClearOriginalEffectAnimation(p,ops);
  if(id){const auto resource=ops.LoadOriginalEffectResourceFromManager(0x82e7ba00u,id,0u,0u),component=ops.ReadWord(p+176u);ops.WriteWord(p+220u,resource);ops.WriteWord(component+148u,resource);}
  const auto resource=ops.ReadWord(p+220u);ops.WriteWord(p+196u,0u);
  ops.WriteWord(p+208u,ops.ReadWord(0x820005a0u));ops.WriteWord(p+204u,ops.ReadWord(0x820006e4u));
  if(!resource)return;
  ops.WriteWord(p+204u,ops.ReadWord(resource+36u));ops.WriteWord(p+232u,ops.ReadWord(resource+68u)>>30u);
  if(!ops.ReadWord(resource+28u)||!ops.ReadWord(resource+32u))return;
  ClearOriginalEffectAnimation(p,ops);
  const auto a=ops.AllocateVmValue(164u,5u);if(a)InitializeOriginalCivilianAnimationState(a,ops);ops.WriteWord(p+228u,a);
  const auto config=ops.ReadWord(p+220u),anim=ops.ReadWord(p+228u);ops.LoadOriginalEffectAnimation(anim,ops.ReadWord(config+28u));
  const auto config2=ops.ReadWord(p+220u),anim2=ops.ReadWord(p+228u);ops.ConfigureOriginalEffectAnimation(anim2,0u,ops.ReadWord(config2+32u),0u);
  const auto anim3=ops.ReadWord(p+228u);ops.SetOriginalEffectAnimationSpeed(anim3,0u,ops.ReadWord(0x82000428u));
}
template<class Ops> void LoadOriginalEffectResourceNative(std::uint32_t p,std::uint32_t id,std::uint32_t scratch,Ops& ops){
  LoadOriginalEffectResourceWithQueue(p,id,scratch,ops,[&](auto manager,auto node){ops.QueueOriginalEmitterDestruction(manager,node);});
}
} // namespace hulk::eor::source_fields
