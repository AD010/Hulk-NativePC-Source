#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 826B1F48, 826B3148 and 826B3600. These are original source
// address operations, not host object layouts. The +12 payload differs
// in width: 3148 writes a word; 3600 only writes a byte.
template<class Ops> std::uint32_t InitializeOriginalVmScalarValue(std::uint32_t p,
    bool byte_payload,Ops& ops) {
  ops.WriteWord(p+8u,0u);
  ops.WriteWord(p,0x820725a8u);
  ops.WriteWord(p+4u,1u);
  const auto vtable=byte_payload?0x82000500u:0x82000498u;
  const auto counter=byte_payload?0x82ed29f8u:0x82ed29c4u;
  ops.WriteWord(p,vtable);
  ops.WriteWord(counter,ops.ReadWord(counter)+1u);
  if(byte_payload)ops.WriteByte(p+12u,0u);
  else ops.WriteWord(p+12u,0u);
  return p;
}
// USA 826B31A0 and 826B3658 (also 826B3830). Base destruction
// 826B2018 sets its own vtable. These bodies do not release storage.
template<class Ops> void DestroyOriginalVmScalarValue(std::uint32_t p,
    bool byte_payload,Ops& ops) {
  const auto vtable=byte_payload?0x82000500u:0x82000498u;
  const auto counter=byte_payload?0x82ed29f8u:0x82ed29c4u;
  ops.WriteWord(p,vtable);
  ops.WriteWord(counter,ops.ReadWord(counter)-1u);
  ops.WriteWord(p,0x82001288u);
}
// USA 826B37E0: allocate (16,16), construct only on success.
// The allocator remains an explicit original call boundary.
template<class Ops> std::uint32_t CreateOriginalVmByteValue(Ops& ops) {
  const auto p=ops.AllocateVmValue(16u,16u);
  return p?InitializeOriginalVmScalarValue(p,true,ops):0u;
}
// USA 826B3820: placement factory, no allocation and null allowed.
template<class Ops> std::uint32_t ConstructOriginalVmByteValue(std::uint32_t p,Ops& ops) {
  return p?InitializeOriginalVmScalarValue(p,true,ops):0u;
}
} // namespace hulk::eor::source_fields
