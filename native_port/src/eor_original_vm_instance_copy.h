#pragma once
#include "eor_original_vm_instance_reference.h"
#include "eor_original_vm_float_ops.h"

namespace hulk::eor::source_fields {
// 826C38A8/826C3910. Source and destination chains are disjoint.
// Original copies all nodes, silently skipping failed allocations.
template<class Ops> void AppendOriginalVmInstanceChain(std::uint32_t dst,std::uint32_t src,Ops& ops){
  auto last=ops.ReadWord(src);auto p=last?ops.ReadWord(last+4u):0u;
  while(p){const auto next=p==ops.ReadWord(src)?0u:ops.ReadWord(p+4u);AppendOriginalVmInstanceNode(dst,ops.ReadWord(p),ops);p=next;}
}
template<class Ops> void PrependOriginalVmInstanceChain(std::uint32_t dst,std::uint32_t src,Ops& ops){
  for(auto p=ops.ReadWord(src);p;){const auto next=ops.ReadWord(p+8u);PrependOriginalVmInstanceNode(dst,ops.ReadWord(p),ops);p=next;}
}
// 826BC998 -> 826B39B8. Registration and notification are explicit
// synchronous boundaries. Source/destination are distinct live objects;
// +16 is not copied. No assertion about concrete owner registry ABI.
template<class Ops,class Unregister,class Register,class Notify> void CopyOriginalVmInstanceReference(std::uint32_t dst,std::uint32_t src,Ops& ops,Unregister unregister,Register register_owner,Notify notify){
  ClearOriginalVmInstanceNodes(dst+20u,ops);
  PrependOriginalVmInstanceChain(dst+20u,src+20u,ops);
  const auto owner=ops.ReadWord(src+12u),old=ops.ReadWord(dst+12u);
  if(old){unregister(old,0u,dst+12u);ops.WriteWord(dst+12u,0u);}
  if(owner){register_owner(owner,0u,dst+12u);ops.WriteWord(dst+12u,owner);}
  notify(dst);
}
// Native guarded conversion of an unresolved p value. 826BCBC8 selects
// b/r/p by signed low byte. Original b/r allocate then write payload;
// p allocates and calls virtual copy slot68. Host rejects resolved owner
// and rolls back a partial clone; +16 remains untouched as in original.
template<class Ops> std::uint32_t ConvertGuardedVmInstanceReference(std::uint32_t src,std::uint32_t type,Ops& ops){
  if(!src||ops.ReadWord(src)!=0x82072898u||ops.ReadWord(src+12u))return 0u;
  const auto tag=type&255u;
  if(tag==98u){const auto p=CreateOriginalVmByteValue(ops);if(p)ops.WriteByte(p+12u,0u);return p;}
  if(tag==114u){const auto p=CreateOriginalVmReferenceValue(ops);if(p){const auto last=ops.ReadWord(src+20u);ops.WriteWord(p+12u,last?ops.ReadWord(last):0u);}return p;}
  if(tag!=112u)return 0u;
  const auto p=CreateGuardedVmInstanceReference(false,ops);if(!p)return 0u;
  for(auto node=ops.ReadWord(src+20u);node;node=ops.ReadWord(node+8u)){
    if(!PrependOriginalVmInstanceNode(p+20u,ops.ReadWord(node),ops)){
      DeleteOriginalVmInstanceReference(p,1u,ops,[](auto,auto,auto){});return 0u;
    }
  }
  return p;
}
} // namespace hulk::eor::source_fields
