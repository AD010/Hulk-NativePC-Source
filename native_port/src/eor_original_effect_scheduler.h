#pragma once
#include "eor_original_vm_script_manager.h"

namespace hulk::eor::source_fields {
// USA 822E3A88. 76-byte start command. The original initializes fields
// then clears the entire aligned 64-byte region at +12 via memset.
// Preserve both phases, including source reads preceding the clear.
template<class Ops> void InitializeOriginalEffectStartCommand(std::uint32_t p,Ops& ops){
  const auto zero=ops.ReadWord(0x820005a0u),one=ops.ReadWord(0x82000428u);
  ops.WriteWord(p,0x82017450u);ops.WriteWord(p+8u,0u);ops.WriteWord(p+4u,0u);
  const auto q=p+12u;
  ops.WriteWord(q,0u);ops.WriteWord(q+4u,0u);
  for(auto offset:{16u,12u,8u})ops.WriteWord(q+offset,zero);
  for(auto offset:{20u,24u,28u})ops.WriteWord(q+offset,ops.ReadWord(0x82e3109cu+offset-20u));
  ops.WriteWord(q+32u,0u);ops.WriteWord(q+44u,one);ops.WriteWord(q+36u,0u);ops.WriteWord(q+40u,0xffffffffu);
  ops.WriteByte(q+48u,1u);ops.WriteByte(q+49u,0u);ops.WriteByte(q+50u,0u);
  for(std::uint32_t i=0;i<64u;i+=4u)ops.WriteWord(q+i,0u);
}
// USA 82364F68. Preserve the second virtual84 call on hit.
template<class Ops> std::uint32_t ReadOriginalEffectOwnerId(std::uint32_t owner,Ops& ops){
  if(!ops.CallEffectOwnerWord(ops.ReadWord(ops.ReadWord(owner)+84u),owner))return 0xffffffffu;
  return ops.ReadWord(ops.CallEffectOwnerWord(ops.ReadWord(ops.ReadWord(owner)+84u),owner)+4u);
}
// USA 822E1C90. Triple virtual88 call on the populated branch; otherwise
// resolve owner ID through 82364F68, and manager+48/+20/+4 separately.
// Request float words are copied in the original order (finite binary32).
template<class Ops> void PopulateOriginalEffectStartCommand(std::uint32_t p,std::uint32_t request,Ops& ops){
  if(const auto owner=ops.ReadWord(request+32u)){
    const auto query=[&](){return ops.CallEffectOwnerWord(ops.ReadWord(ops.ReadWord(owner)+88u),owner);};
    if(query()){
      ops.WriteWord(p+64u,ops.ReadWord(query()+4u));
      ops.WriteWord(p+68u,ops.ReadWord(ops.ReadWord(query()+8u)+4u));
    }else{
      (void)ops.ReadWord(0x82e5aa94u); // unused manager argument to 82364F68
      ops.WriteWord(p+64u,ReadOriginalEffectOwnerId(owner,ops));
      const auto manager=ops.ReadWord(0x82e5aa94u);
      ops.WriteWord(p+68u,ops.ReadWord(ops.ReadWord(ops.ReadWord(manager+48u)+20u)+4u));
    }
  }else{ops.WriteWord(p+64u,0xffffffffu);ops.WriteWord(p+68u,0xffffffffu);}
  for(std::uint32_t i=0;i<48u;i+=4u)ops.WriteWord(p+12u+i,ops.ReadWord(request+i));
  for(std::uint32_t i=48u;i<51u;++i)ops.WriteByte(p+12u+i,ops.ReadByte(request+i));
}
// USA 822E12A0 -> 82364C20/826C3828/82364FE0 (low-byte flag zero).
// Allocations must succeed and scheduler global remain live throughout the
// synchronous operation, as in the original. Queue owns command storage.
template<class Ops> void AttachOriginalEffectNative(std::uint32_t handle,std::uint32_t request,Ops& ops){
  if(!ops.ReadWord(0x82e5aa94u))return;
  ops.WriteWord(handle+8u,ops.ReadWord(0x82e52e68u));
  ops.WriteWord(0x82e52e68u,ops.ReadWord(0x82e52e68u)+1u);
  PrependOriginalScriptFrame(0x82e52e7cu,handle,ops);
  const auto p=ops.AllocateVmValue(76u,23u);
  if(p)InitializeOriginalEffectStartCommand(p,ops);
  ops.WriteWord(p+4u,ops.ReadWord(handle+8u));
  PopulateOriginalEffectStartCommand(p,request,ops);
  PrependOriginalScriptFrame(ops.ReadWord(0x82e5aa94u)+4u,p,ops);
}
// USA 8261D740/82654658/82654668. Stop all currently linked emitters.
// 826C01C8 is a literal blr; retain the otherwise unused first +144 read.
// All component links are live; if +220 exists its nested +40 link must
// be live (the original would otherwise read address 4).
template<class Ops> void StopOriginalEffectInstance(std::uint32_t p,Ops& ops){
  const auto flags=ops.ReadByte(p+192u),time=ops.ReadWord(p+204u),list=ops.ReadWord(p+224u);
  ops.WriteWord(p+208u,time);ops.WriteByte(p+192u,flags|36u);
  for(auto n=ops.ReadWord(list);n;){
    const auto next=ops.ReadWord(n+12u);
    ops.WriteByte(n+180u,ops.ReadByte(n+180u)&223u);
    (void)ops.ReadWord(n+144u);
    ops.WriteWord(n+68u,ops.ReadWord(ops.ReadWord(n+144u)+24u));
    n=next;
  }
  if(const auto link=ops.ReadWord(p+220u)){
    const auto inner=ops.ReadWord(link+40u);
    ops.WriteWord(p+196u,ops.ReadWord(inner?inner+12u:4u));
  }
}
// Common tail of USA 822E1500 and 822E15E8. Find matching handle by
// following previous links from the tail; remove at most one node.
// Stop command owns 16/16 storage. Owner reset precedes this function.
template<class Ops> void QueueOriginalEffectStop(std::uint32_t handle,std::uint32_t code,Ops& ops){
  if(!ops.ReadWord(0x82e5aa94u))return;
  constexpr std::uint32_t list=0x82e52e7cu;
  for(auto n=ops.ReadWord(list);n;n=ops.ReadWord(n+8u)){
    if(ops.ReadWord(n)==handle){RemoveOriginalScriptFrame(list,n,ops);break;}
  }
  const auto p=ops.AllocateVmValue(16u,16u);
  if(p){ops.WriteWord(p,0x8201732cu);ops.WriteWord(p+8u,0u);ops.WriteWord(p+4u,0u);ops.WriteByte(p+12u,0u);}
  ops.WriteWord(p+4u,ops.ReadWord(handle+8u));ops.WriteByte(p+12u,code);
  PrependOriginalScriptFrame(ops.ReadWord(0x82e5aa94u)+4u,p,ops);
}
// USA 822E1500. Owner-reference reset may mutate scheduler state.
template<class Ops> void StopOriginalEffectNative(std::uint32_t handle,Ops& ops){
  const auto instance=ops.ReadWord(handle+4u);if(!instance)return;
  StopOriginalEffectInstance(instance,ops);ops.SetOwnerReference(handle+4u,0u);
  QueueOriginalEffectStop(handle,1u,ops);
}
// USA 822E15E8. A distinct mode: set only 0x20 and enqueue code 9;
// do not invoke the normal emitter/time reset from 8261D740.
template<class Ops> void StopOriginalEffectMode9(std::uint32_t handle,Ops& ops){
  const auto instance=ops.ReadWord(handle+4u);if(!instance)return;
  ops.WriteByte(instance+192u,ops.ReadByte(instance+192u)|32u);
  ops.SetOwnerReference(handle+4u,0u);QueueOriginalEffectStop(handle,9u,ops);
}
} // namespace hulk::eor::source_fields
