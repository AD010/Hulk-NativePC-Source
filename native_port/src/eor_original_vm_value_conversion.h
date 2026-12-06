#pragma once
#include "eor_original_vm_typed_values.h"

namespace hulk::eor::source_fields {
// USA 826C18D0: count bytes excluding NUL; null input has length zero.
// Tagged-string ownership remains the original 826C1878 call boundary.
template<class Ops> std::uint32_t AssignOriginalVmString(std::uint32_t slot,
    std::uint32_t text,Ops& ops) {
  std::uint32_t length=0;
  if(text)while(ops.ReadByte(text+length))++length;
  ops.AssignVmStringStorage(slot,text,length);
  return slot;
}
// USA 82A3040C is a tail thunk to 823731F8. Original source layout,
// including the tagged empty-string token; not a host C++ object layout.
template<class Ops> std::uint32_t InitializeOriginalVmStringValue(std::uint32_t p,
    std::uint32_t text,Ops& ops) {
  ops.WriteWord(p+8u,0u);
  ops.WriteWord(p,0x820725a8u);
  ops.WriteWord(p+4u,1u);
  ops.WriteWord(p,0x820272b8u);
  ops.WriteWord(p+12u,0x82ed2df2u);
  AssignOriginalVmString(p+12u,text,ops);
  ops.WriteWord(0x82ed3614u,ops.ReadWord(0x82ed3614u)+1u);
  return p;
}
// USA 826B389C..826B3944. Scratch points to original stack+80 and
// reserves 8+256 bytes. 826AF970 initializes the buffer; 826AF1E0
// is a no-op. The virtual formatter is slot +52, maximum 255 bytes.
// Integer allocation success is a precondition for a valid write: the
// original still attempts to store at address 12 if allocation fails.
// Ops must enforce the original address space's memory access contract.
template<class Ops> std::uint32_t ConvertOriginalVmByteValue(std::uint32_t source,
    std::uint32_t type,std::uint32_t scratch,Ops& ops) {
  switch(type&0xffu) {
    case 0x69u: {
      const auto p=ops.AllocateVmValue(16u,16u);
      if(p)InitializeOriginalVmScalarValue(p,false,ops);
      const auto value=ops.ReadByte(source+12u);
      ops.WriteWord(p+12u,value);
      return p;
    }
    case 0x73u: {
      ops.WriteWord(scratch,scratch+8u);
      ops.WriteWord(scratch+4u,256u);
      ops.WriteByte(scratch+8u,0u);
      const auto buffer=ops.ReadWord(scratch);
      const auto method=ops.ReadWord(ops.ReadWord(source)+52u);
      ops.CallVmStringFormatter(method,source,buffer,255u);
      const auto p=ops.AllocateVmValue(16u,16u);
      return p?InitializeOriginalVmStringValue(p,ops.ReadWord(scratch),ops):0u;
    }
    default:return 0u;
  }
}
} // namespace hulk::eor::source_fields
