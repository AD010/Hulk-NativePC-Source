#pragma once
#include "eor_original_vm_reference_ops.h"

namespace hulk::eor::source_fields {
// USA 82C12590 initializes the identifier used by the 'this' binder.
// Source literal at 820728E8 is "this"; call after CRC startup.
template<class Ops> void InitializeOriginalVmThisIdentifier(Ops& ops){
  ops.WriteWord(0x82ed2de8u,HashOriginalVmIdentifier(0x820728e8u,ops));
}
// 826C37B0: head is the last node of a forward circular chain; +8
// links backward, terminating at the first node. Append retains order.
// A bool is provided for guarded callers; original leaves state unchanged
// on allocation failure. All chains must be live, valid and exclusive.
template<class Ops> bool AppendOriginalVmInstanceNode(std::uint32_t slot,std::uint32_t id,Ops& ops){
  const auto p=ops.AllocateVmValue(12u,12u);if(!p)return false;
  ops.WriteWord(p,id);const auto old=ops.ReadWord(slot);ops.WriteWord(p+8u,old);
  if(old){ops.WriteWord(p+4u,ops.ReadWord(old+4u));ops.WriteWord(old+4u,p);}
  else ops.WriteWord(p+4u,p);
  ops.WriteWord(slot,p);return true;
}
// 826C3828: prepend; slot remains last except when initially empty.
template<class Ops> bool PrependOriginalVmInstanceNode(std::uint32_t slot,std::uint32_t id,Ops& ops){
  const auto p=ops.AllocateVmValue(12u,12u);if(!p)return false;
  ops.WriteWord(p,id);ops.WriteWord(p+8u,0u);const auto old=ops.ReadWord(slot);
  if(old){const auto first=ops.ReadWord(old+4u);ops.WriteWord(old+4u,p);ops.WriteWord(p+4u,first);ops.WriteWord(first+8u,p);}
  else{ops.WriteWord(p+4u,p);ops.WriteWord(slot,p);}return true;
}
// 826C3A30: free nodes in forward order, saving next before release.
// Node payload is not destroyed. No owner callback is implied.
template<class Ops> void ClearOriginalVmInstanceNodes(std::uint32_t slot,Ops& ops){
  const auto last=ops.ReadWord(slot);auto p=last?ops.ReadWord(last+4u):0u;
  while(p){const auto next=p==last?0u:ops.ReadWord(p+4u);ops.ReleaseVmValue(p,12u,12u);p=next;}
  ops.WriteWord(slot,0u);
}
// 826C3B30 / 826C3B50: reverse-chain count and search, most recent first.
template<class Ops> std::uint32_t CountOriginalVmInstanceNodes(std::uint32_t slot,Ops& ops){
  std::uint32_t n=0;for(auto p=ops.ReadWord(slot);p;p=ops.ReadWord(p+8u))++n;return n;
}
template<class Ops> std::uint32_t FindOriginalVmInstanceNode(std::uint32_t slot,std::uint32_t id,Ops& ops){
  auto p=ops.ReadWord(slot);while(p&&ops.ReadWord(p)!=id)p=ops.ReadWord(p+8u);return p;
}
// 826BCB70: exact construction writes. +16 is not initialized here;
// it is a separate archive field and must not be exposed as initialized.
template<class Ops> std::uint32_t InitializeOriginalVmInstanceReference(std::uint32_t p,Ops& ops){
  ops.WriteWord(p+8u,0u);ops.WriteWord(p,0x820725a8u);ops.WriteWord(p+4u,1u);
  ops.WriteWord(p,0x82072898u);ops.WriteWord(p+12u,0u);ops.WriteWord(p+20u,0u);
  ops.WriteWord(0x82ed2de4u,ops.ReadWord(0x82ed2de4u)+1u);return p;
}
// 826BC3E8: clear path chain, append initialized 'this' identifier.
// Failure leaves an empty chain. Original binder does not signal failure.
template<class Ops> bool BindOriginalVmThis(std::uint32_t p,Ops& ops){
  ClearOriginalVmInstanceNodes(p+20u,ops);return AppendOriginalVmInstanceNode(p+20u,ops.ReadWord(0x82ed2de8u),ops);
}
// 826BC2F8 / 826BC4A8: external registration cleanup is explicit, not
// an invented object ABI. In the native ownerless domain +12 stays zero.
template<class Ops,class Unregister> std::uint32_t DeleteOriginalVmInstanceReference(std::uint32_t p,std::uint32_t flags,Ops& ops,Unregister unregister){
  ops.WriteWord(p,0x82072898u);ops.WriteWord(0x82ed2de4u,ops.ReadWord(0x82ed2de4u)-1u);
  ClearOriginalVmInstanceNodes(p+20u,ops);
  const auto owner=ops.ReadWord(p+12u);if(owner){unregister(owner,0u,p+12u);ops.WriteWord(p+12u,0u);}
  ops.WriteWord(p,0x82001288u);if(flags&1u)ops.ReleaseVmValue(p,24u,24u);return p;
}
// 826BC050: truth depends on resolved owner, not the path chain.
template<class Ops> bool OriginalVmInstanceTruth(std::uint32_t p,Ops& ops){return ops.ReadWord(p+12u)!=0u;}
// Guarded factory for literal-only references. 'this' requires completed
// original identifier initialization; a failed path allocation rolls back.
template<class Ops> std::uint32_t CreateGuardedVmInstanceReference(bool self,Ops& ops){
  if(self&&!ops.ReadWord(0x82ed2de8u))return 0u;
  const auto p=ops.AllocateVmValue(24u,24u);if(!p)return 0u;
  InitializeOriginalVmInstanceReference(p,ops);
  if(!self||BindOriginalVmThis(p,ops))return p;
  DeleteOriginalVmInstanceReference(p,1u,ops,[](auto,auto,auto){});return 0u;
}
} // namespace hulk::eor::source_fields
