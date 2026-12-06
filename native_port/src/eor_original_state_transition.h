#pragma once
#include <cstdint>
#include <initializer_list>

namespace hulk::eor::source_fields {
// USA 825BB3B4..825BB54C. Logical body with source scratch addresses;
// event construction, dispatch, virtual calls and lifetime operations
// remain explicit ABI boundaries. No host-pointer or live VM claim.
// A nonzero return means a different requested state was observed, NOT
// that the state was committed: a query result can veto the change.
template<class Ops> std::uint32_t TransitionOriginalStateWitness(
    std::uint32_t owner,std::uint32_t requested,std::uint32_t sender,
    std::uint32_t scratch,Ops& ops) {
  const auto resource=ops.ReadWord(owner+124u);
  if(!resource)return 0u;
  const auto previous=ops.ReadWord(resource+24u);
  if(previous==requested)return 0u;
  if(!sender)sender=owner;
  const auto local=scratch+96u,event=scratch+128u,link=scratch+80u;
  for(unsigned offset: {128u,132u,136u,140u,144u,148u,160u,164u})
    ops.WriteWord(scratch+offset,0u);
  ops.ConstructStateArgument(local,requested);
  ops.WriteWord(event+16u,sender);
  ops.WriteWord(link,local);
  ops.WriteWord(event+12u,1u);
  ops.WriteWord(event+4u,0x820636e8u);
  ops.WriteWord(event+8u,link);
  ops.WriteWord(event,0x29c05d30u);
  bool allowed=true;
  if(const auto result=ops.QueryStateEvent(owner,event)) {
    const auto type=ops.CallStateResultVirtual(ops.ReadWord(ops.ReadWord(result)+44u),result);
    if((type&255u)!=122u)
      allowed=(ops.CallStateResultVirtual(ops.ReadWord(ops.ReadWord(result)+64u),result)&255u)!=0u;
    ops.ReleaseStateResult(result);
  }
  ops.WriteWord(event+8u,0u);
  ops.WriteWord(event+12u,0u);
  if(allowed) {
    if(previous) {
      ops.WriteWord(event+16u,sender);
      ops.WriteWord(event+4u,0x820636dcu);
      ops.WriteWord(event,0x5850eb22u);
      ops.NotifyStateEvent(owner,event);
    }
    // Leave handlers may replace the original resource pointer.
    ops.WriteWord(ops.ReadWord(owner+124u)+24u,requested);
    ops.WriteWord(event+16u,sender);
    ops.WriteWord(event+4u,0x820636d0u);
    ops.WriteWord(event,0x5c71a331u);
    ops.NotifyStateEvent(owner,event);
  }
  ops.DestroyStateArgument(local);
  ops.DestroyStateTemporary(scratch+164u);
  ops.DestroyStateTemporary(scratch+160u);
  return 1u;
}
} // namespace hulk::eor::source_fields
