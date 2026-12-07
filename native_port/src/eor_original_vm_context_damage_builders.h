#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 825B8530: membership predicate, not unconditional manager lookup.
template<class Ops> std::uint32_t OriginalDamageActiveManager(std::uint32_t p,Ops& ops){
  return (ops.ReadWord(p+16u)&0x40000000u)?0u:ops.ReadWord(p+96u);
}
// USA 825B90F8: notify only once, publish flag before virtual384 and
// owner-registry mode5 notification. Both callbacks are synchronous.
template<class Ops> void NotifyOriginalDamageRelease(std::uint32_t p,Ops& ops){
  const auto manager=ops.ReadWord(p+96u);if(!manager)return;
  const auto flags=ops.ReadWord(p+16u);if(flags&0x00010000u)return;
  const auto vt=ops.ReadWord(p),method=ops.ReadWord(vt+384u);
  ops.WriteWord(p+16u,flags|0x00010000u);
  ops.CallDamagePrepare(method,p,manager);
  ops.NotifyDamageOwner(p,5u);
}
// USA 825E4D50. Requires live manager, object, valid intrusive links and
// finite child traversal. Callbacks must preserve objects still accessed.
// No guessed locking, reference counts, or host-pointer reinterpretation.
template<class Ops> void QueueOriginalDamageRelease(std::uint32_t manager,std::uint32_t p,Ops& ops){
  NotifyOriginalDamageRelease(p,ops);
  if(ops.ReadWord(p+16u)&0x20000000u)return;
  if(!ops.ReadWord(manager+508u)){
    ops.CallDamageDestroy(ops.ReadWord(ops.ReadWord(p)),p);return;
  }
  if(ops.ReadWord(manager+492u)==p)ops.WriteWord(manager+492u,ops.ReadWord(p+104u));
  if(OriginalDamageActiveManager(p,ops)){
    const auto next=ops.ReadWord(p+104u),prev=ops.ReadWord(p+100u);
    if(next)ops.WriteWord(next+100u,prev);
    else ops.WriteWord(ops.ReadWord(manager+496u)+100u,prev);
    if(ops.ReadWord(manager+496u)==p)ops.WriteWord(manager+496u,next);
    else ops.WriteWord(prev+104u,next);
  }
  ops.WriteWord(p+104u,0u);
  const auto head=ops.ReadWord(manager+500u);
  if(head){
    const auto prev=ops.ReadWord(head+100u);
    ops.WriteWord(head+100u,p);ops.WriteWord(p+100u,prev);ops.WriteWord(prev+104u,p);
  }else{ops.WriteWord(p+100u,p);ops.WriteWord(manager+500u,p);}
  const auto flags=ops.ReadWord(p+16u),children=ops.ReadWord(p+124u);
  ops.WriteWord(p+16u,flags|0x20000000u);
  if(children){
    auto child=ops.ReadWord(children);
    while(child){
      ops.WriteWord(children+4u,ops.ReadWord(child+112u));
      QueueOriginalDamageRelease(manager,child,ops);
      child=ops.ReadWord(children+4u);
    }
  }
}
// USA 825B8550: no manager -> tail dispatch virtual0, otherwise actual
// recovered manager routine. The caller owns the lifetime of its slot.
template<class Ops> void ReleaseOriginalDamageAttachment(std::uint32_t p,Ops& ops){
  const auto manager=ops.ReadWord(p+96u);
  if(manager)QueueOriginalDamageRelease(manager,p,ops);
  else ops.CallDamageDestroy(ops.ReadWord(ops.ReadWord(p)),p);
}
// USA 824B3A10 and its three registered wrappers. Assignment to null
// always occurs after release (even if slot was already null). Delegate
// to recovered owner registry reset through explicit backend contract.
template<class Ops> bool TryBuildOriginalContextDamage(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  switch(method){
    case 0x82401420u:case 0x82164720u:
    case 0x8244b190u:case 0x8217b990u:
    case 0x8245ec98u:case 0x82162ca0u:break;
    default:return false;
  }
  if constexpr(requires(U a){ops.CallDamagePrepare(a,a,a);ops.NotifyDamageOwner(a,a);ops.CallDamageDestroy(a,a);ops.ResetDamageOwnerSlot(a);ops.WriteWord(a,a);}){
    const auto owner=ops.ReadWord(frame+12u),slot=owner+1420u;
    if(const auto p=ops.ReadWord(slot))ReleaseOriginalDamageAttachment(p,ops);
    ops.ResetDamageOwnerSlot(slot);return true;
  }else return false;
}
} // namespace hulk::eor::source_fields
