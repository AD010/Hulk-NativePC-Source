#pragma once
#include "eor_original_civilian_constructor.h"
#include <concepts>

namespace hulk::eor::source_fields {
// USA 825B8530. Membership is suppressed by source flag bit 30.
template<class Ops> std::uint32_t OriginalSwapMembership(std::uint32_t p,Ops& ops){
  return (ops.ReadWord(p+16u)&0x40000000u)?0u:ops.ReadWord(p+96u);
}
// USA 825B8BD8, reached by Civilian virtual304 through 8217B310/8224E820.
// Matrix copy is ordered; source floats must be finite binary32.
// The two virtual176 calls are intentionally separate.
template<class Ops> void CopyOriginalCivilianMatrix(std::uint32_t p,std::uint32_t matrix,Ops& ops){
  for(std::uint32_t i=0;i<64u;i+=4u)ops.WriteWord(p+32u+i,ops.ReadWord(matrix+i));
  if(ops.CallCivilianSwapWord(ops.ReadWord(ops.ReadWord(p)+176u),p)){
    const auto body=ops.CallCivilianSwapWord(ops.ReadWord(ops.ReadWord(p)+176u),p);
    ops.CallCivilianSwapVoid(ops.ReadWord(ops.ReadWord(body)+12u),body);
  }
  ops.NotifyCivilianObject(p,7u); // 826C9458
}
// USA 825B90F8. Set notification flag before virtual384 and event 5.
template<class Ops> void DeactivateOriginalSwapObject(std::uint32_t p,Ops& ops){
  const auto manager=ops.ReadWord(p+96u);
  if(manager){const auto flags=ops.ReadWord(p+16u);if(!(flags&0x10000u)){
    const auto method=ops.ReadWord(ops.ReadWord(p)+384u);
    ops.WriteWord(p+16u,flags|0x10000u);ops.CallCivilianSwapBinary(method,p,manager);
    ops.NotifyCivilianObject(p,5u);
  }}
}
// USA 825E4D50. Defer deletion through manager+500; active objects
// are unlinked from manager+492/+496. Existing circular links must be
// valid, callbacks synchronous, and child ownership graph acyclic.
// This routine does not perform the later destruction-list drain.
template<class Ops> void QueueOriginalSwapRemoval(std::uint32_t manager,std::uint32_t p,Ops& ops){
  DeactivateOriginalSwapObject(p,ops);
  if(ops.ReadWord(p+16u)&0x20000000u)return;
  if(!ops.ReadWord(manager+508u)){
    ops.CallCivilianSwapVoid(ops.ReadWord(ops.ReadWord(p)),p);return;
  }
  if(ops.ReadWord(manager+492u)==p)ops.WriteWord(manager+492u,ops.ReadWord(p+104u));
  if(OriginalSwapMembership(p,ops)){
    const auto previous=ops.ReadWord(p+104u),next=ops.ReadWord(p+100u);
    if(previous)ops.WriteWord(previous+100u,next);
    else ops.WriteWord(ops.ReadWord(manager+496u)+100u,next);
    if(ops.ReadWord(manager+496u)==p)ops.WriteWord(manager+496u,previous);
    else ops.WriteWord(next+104u,previous);
  }
  ops.WriteWord(p+104u,0u);
  if(const auto tail=ops.ReadWord(manager+500u)){
    const auto first=ops.ReadWord(tail+100u);
    ops.WriteWord(tail+100u,p);ops.WriteWord(p+100u,first);ops.WriteWord(first+104u,p);
  }else{ops.WriteWord(p+100u,p);ops.WriteWord(manager+500u,p);}
  const auto flags=ops.ReadWord(p+16u),children=ops.ReadWord(p+124u);
  ops.WriteWord(p+16u,flags|0x20000000u);
  if(children)for(auto child=ops.ReadWord(children);child;child=ops.ReadWord(children+4u)){
    ops.WriteWord(children+4u,ops.ReadWord(child+112u));QueueOriginalSwapRemoval(manager,child,ops);
  }
}
// USA 825B8550. A missing manager invokes virtual0 immediately.
template<class Ops> void ReleaseOriginalSwapObject(std::uint32_t p,Ops& ops){
  if(const auto manager=ops.ReadWord(p+96u))QueueOriginalSwapRemoval(manager,p,ops);
  else ops.CallCivilianSwapVoid(ops.ReadWord(ops.ReadWord(p)),p);
}
// USA 822087C8 and 826C3828. Each tracked entry owns a separate
// 4-byte reference slot. If node allocation fails, destroy the slot
// and release its storage; do not increment count. Original 4/4
// allocation must succeed. The return is the new node, not the object.
template<class Ops> std::uint32_t TrackOriginalCivilianSwap(std::uint32_t list,std::uint32_t object,Ops& ops){
  if(!object)return 0u;
  const auto slot=ops.AllocateVmValue(4u,4u);
  if(slot)ops.WriteWord(slot,0u);
  ops.SetOwnerReference(slot,object);
  const auto node=ops.AllocateVmValue(12u,12u);
  if(node){
    ops.WriteWord(node,slot);ops.WriteWord(node+8u,0u);
    if(const auto tail=ops.ReadWord(list)){
      const auto head=ops.ReadWord(tail+4u);ops.WriteWord(tail+4u,node);ops.WriteWord(node+4u,head);ops.WriteWord(head+8u,node);
    }else{ops.WriteWord(node+4u,node);ops.WriteWord(list,node);}
    ops.WriteWord(list+4u,ops.ReadWord(list+4u)+1u);
  }else if(slot){ops.ResetOwnerReference(slot);ops.ReleaseVmValue(slot,4u,4u);}
  return node;
}
// USA 82462688. Original allocation must succeed. Resource init
// 8224F7B0 and world registration 825E6340
// remain explicit services. Do not activate in the VM until verified.
template<class Ops,class Resource,class World> void SwapOriginalPoliceToCivilianWith(std::uint32_t owner,std::uint32_t transfer,Ops& ops,Resource resource,World world){
  if(!ops.ReadByte(owner+1460u))return;
  auto p=ops.AllocateVmValue(1104u,44u);
  if(p)p=InitializeOriginalCivilian(p,ops);
  const auto method=ops.ReadWord(ops.ReadWord(p)+304u);
  if(method==0x8217b310u)CopyOriginalCivilianMatrix(p,owner+32u,ops);
  else ops.CallCivilianSwapBinary(method,p,owner+32u);
  resource(p,ops.ReadWord(owner+1464u));
  world(OriginalSwapMembership(owner,ops),p);
  (void)TrackOriginalCivilianSwap(ops.ReadWord(0x82e4fe1cu)+204u,p,ops);
  // 82158170 -> 8224EC70 sets owner reference at +772.
  // 82137B80 -> 8224E640 is a literal blr.
  if(transfer&255u)ops.SetOwnerReference(p+772u,ops.ReadWord(owner+436u));
  ops.WriteByte(owner+1461u,1u);ReleaseOriginalSwapObject(owner,ops);
}
// Compatibility test/service entry. The native VM composition instead
// invokes the recovered resource and world functions through the same body.
template<class Ops> void SwapOriginalPoliceToCivilian(std::uint32_t owner,std::uint32_t transfer,Ops& ops){
  SwapOriginalPoliceToCivilianWith(owner,transfer,ops,[&](auto p,auto id){ops.InitializeCivilianSwapResource(p,id);},
    [&](auto manager,auto p){ops.RegisterCivilianSwapWorld(manager,p);});
}
} // namespace hulk::eor::source_fields
