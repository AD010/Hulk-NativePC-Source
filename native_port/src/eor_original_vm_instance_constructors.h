#pragma once
#include "eor_original_vm_instance_relative_path.h"

namespace hulk::eor::source_fields {
// USA 826B3A10: initialize a fresh slot, then register mode0 if nonnull.
// Does not read/unregister any prior value; live slots require assignment.
template<class Ops,class Register> std::uint32_t InitializeOriginalOwnerSlot(std::uint32_t slot,std::uint32_t owner,Ops& ops,Register register_owner){
  ops.WriteWord(slot,0u);
  if(owner){register_owner(owner,0u,slot);ops.WriteWord(slot,owner);}
  return slot;
}
// USA 826BBDB0: null and empty names both write zero, otherwise hash the
// complete NUL-terminated text. +16 is independent of owner and path.
template<class Ops> void SetOriginalVmInstanceScopeIdentifier(std::uint32_t p,std::uint32_t name,Ops& ops){
  ops.WriteWord(p+16u,name&&ops.ReadByte(name)?HashOriginalVmIdentifier(name,ops):0u);
}
// USA 826BC9F8: fresh object construction. Register while +20 is still
// untouched, then clear it and increment original count. +16 untouched.
template<class Ops,class Register> std::uint32_t InitializeOriginalVmBoundInstance(std::uint32_t p,std::uint32_t owner,Ops& ops,Register register_owner){
  ops.WriteWord(p+8u,0u);ops.WriteWord(p,0x820725a8u);ops.WriteWord(p+4u,1u);
  ops.WriteWord(p,0x82072898u);
  InitializeOriginalOwnerSlot(p+12u,owner,ops,register_owner);
  ops.WriteWord(p+20u,0u);
  ops.WriteWord(0x82ed2de4u,ops.ReadWord(0x82ed2de4u)+1u);return p;
}
// USA 826BCA68: distinct fresh relative-path constructor. This body
// does not increment the instance count; do not use as an interchangeable
// counted factory. +16 derives from name, owner starts unresolved.
template<class Ops> std::uint32_t InitializeOriginalVmRelativeInstance(std::uint32_t p,std::uint32_t source,std::uint32_t destination,std::uint32_t name,std::uint32_t scratch,Ops& ops){
  ops.WriteWord(p+8u,0u);ops.WriteWord(p,0x820725a8u);ops.WriteWord(p+4u,1u);
  ops.WriteWord(p,0x82072898u);ops.WriteWord(p+12u,0u);ops.WriteWord(p+20u,0u);
  SetOriginalVmInstanceScopeIdentifier(p,name,ops);
  BuildOriginalVmRelativeInstancePath(p,source,destination,scratch,ops);return p;
}
} // namespace hulk::eor::source_fields
