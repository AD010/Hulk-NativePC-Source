#pragma once
#include "eor_original_vm_float_ops.h"

namespace hulk::eor::source_fields {
// USA 826C40D8/826C4138 and 826EDED0/826EDFB0. The four-component
// class has an untouched padding word at +12. Source address layouts.
template<class Ops> std::uint32_t InitializeOriginalVmVectorValue(std::uint32_t p,bool four,Ops& ops){
  ops.WriteWord(p+8u,0u);ops.WriteWord(p,0x820725a8u);ops.WriteWord(p+4u,1u);
  ops.WriteWord(p,four?0x820735f0u:0x82000ed8u);
  const auto counter=four?0x82ed3de4u:0x82ed2e38u;
  ops.WriteWord(counter,ops.ReadWord(counter)+1u);
  for(auto offset=four?16u:12u;offset<(four?32u:24u);offset+=4u)ops.WriteWord(p+offset,0u);
  return p;
}
template<class Ops> void DestroyOriginalVmVectorValue(std::uint32_t p,bool four,Ops& ops){
  ops.WriteWord(p,four?0x820735f0u:0x82000ed8u);
  const auto counter=four?0x82ed3de4u:0x82ed2e38u;
  ops.WriteWord(counter,ops.ReadWord(counter)-1u);ops.WriteWord(p,0x82001288u);
}
// fctiwz result word, exceptions disabled. IBM PowerPC instruction
// reference: truncation toward zero, saturation on overflow, NaN -> INT_MIN.
// FPSCR side effects and enabled floating-point traps are not modeled.
inline std::uint32_t OriginalVmTruncateFloat(std::uint32_t bits){
  const auto value=static_cast<double>(std::bit_cast<float>(bits));
  if(std::isnan(value)||value<=-2147483648.0)return 0x80000000u;
  if(value>=2147483647.0)return 0x7fffffffu;
  return static_cast<std::uint32_t>(static_cast<std::int32_t>(value));
}
// USA 826B2F38 numeric/vector branches. No signaling NaN payload or
// FPSCR side effect claim. The source-faithful default retains attempted
// null-result stores; Guarded deliberately suppresses them. The string
// branch is not implemented here (requires original formatter ABI).
template<bool Guarded=false,class Ops> std::uint32_t ConvertOriginalVmFloatNumeric(std::uint32_t source,std::uint32_t type,Ops& ops){
  const auto tag=type&255u;
  if(tag!=98u&&tag!=105u&&tag!=118u&&tag!=119u)return 0u;
  const auto n=tag==118u?24u:tag==119u?32u:16u;
  const auto p=ops.AllocateVmValue(n,n);
  if(p){if(n==16u)InitializeOriginalVmScalarValue(p,tag==98u,ops);else InitializeOriginalVmVectorValue(p,n==32u,ops);}
  else if constexpr(Guarded)return 0u;
  const auto bits=ops.ReadWord(source+12u);
  if(tag==98u)ops.WriteByte(p+12u,(bits&0x7fffffffu)!=0u);
  else if(tag==105u)ops.WriteWord(p+12u,OriginalVmTruncateFloat(bits));
  else for(auto offset=n-4u;offset>=(n==32u?16u:12u);offset-=4u)ops.WriteWord(p+offset,bits);
  return p;
}
} // namespace hulk::eor::source_fields
