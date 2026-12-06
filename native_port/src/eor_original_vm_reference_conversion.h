#pragma once
#include "eor_original_vm_reference_ops.h"

namespace hulk::eor::source_fields {
// USA 821B2A60/821B2890/821C9590: constructors with supplied payload.
// Their write order differs from default constructors.
template<class Ops> std::uint32_t InitializeOriginalVmScalarFromWord(std::uint32_t p,std::uint32_t word,bool byte,Ops& ops){
  ops.WriteWord(p+8u,0u);ops.WriteWord(p,0x820725a8u);ops.WriteWord(p+4u,1u);
  if(byte)ops.WriteByte(p+12u,word);else ops.WriteWord(p+12u,word);
  ops.WriteWord(p,byte?0x82000500u:0x82000498u);
  const auto counter=byte?0x82ed29f8u:0x82ed29c4u;
  ops.WriteWord(counter,ops.ReadWord(counter)+1u);return p;
}
template<class Ops> std::uint32_t InitializeOriginalVmReferenceFromWord(std::uint32_t p,std::uint32_t word,Ops& ops){
  ops.WriteWord(p+8u,0u);ops.WriteWord(p,0x820725a8u);ops.WriteWord(p+4u,1u);
  ops.WriteWord(p+12u,word);ops.WriteWord(p+16u,0u);ops.WriteWord(p,0x82001cf8u);
  ops.WriteWord(0x82ed2ea0u,ops.ReadWord(0x82ed2ea0u)+1u);return p;
}
// 826CCFE8 / 826CD0B8: 24-byte derived reference, separate counter.
// The meaning of the extra word is not asserted beyond its layout.
template<class Ops> std::uint32_t InitializeOriginalVmDerivedReference(std::uint32_t p,std::uint32_t word,std::uint32_t extra,Ops& ops){
  InitializeOriginalVmReferenceValue(p,ops);ops.WriteWord(p,0x82072db8u);
  ops.WriteWord(0x82ed3130u,ops.ReadWord(0x82ed3130u)+1u);
  ops.WriteWord(p+12u,word);ops.WriteWord(p+20u,extra);return p;
}
template<class Ops> void DestroyOriginalVmDerivedReference(std::uint32_t p,Ops& ops){
  ops.WriteWord(p,0x82072db8u);ops.WriteWord(0x82ed3130u,ops.ReadWord(0x82ed3130u)-1u);
  DestroyOriginalVmReferenceValue(p,ops);
}
// 826C6F70 b/d/i/r branches only. Original checks allocation before
// reading the source payload. The string formatter branch is separate.
template<class Ops> std::uint32_t ConvertOriginalVmReferenceNumeric(std::uint32_t source,std::uint32_t type,Ops& ops){
  const auto tag=type&255u;
  if(tag!=98u&&tag!=100u&&tag!=105u&&tag!=114u)return 0u;
  const auto n=tag==100u?24u:tag==114u?20u:16u;
  const auto p=ops.AllocateVmValue(n,n);if(!p)return 0u;
  const auto word=ops.ReadWord(source+12u);
  if(tag==100u)return InitializeOriginalVmDerivedReference(p,word,0u,ops);
  if(tag==114u)return InitializeOriginalVmReferenceFromWord(p,word,ops);
  return InitializeOriginalVmScalarFromWord(p,tag==98u?static_cast<std::uint32_t>(word!=0u):word,tag==98u,ops);
}
} // namespace hulk::eor::source_fields
