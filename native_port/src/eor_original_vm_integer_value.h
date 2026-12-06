#pragma once
#include "eor_original_vm_typed_values.h"
#include "eor_original_vm_value_mutation.h"

namespace hulk::eor::source_fields {
// USA 826EB5B8: ASCII identifier continuation, not locale dependent.
inline bool OriginalVmIdentifierByte(std::uint32_t c){
  return (c>=65u&&c<=90u)||(c>=97u&&c<=122u)||c==95u||(c>=48u&&c<=57u);
}
inline std::uint32_t OriginalVmHexDigit(std::uint32_t c){
  if(c>=48u&&c<=57u)return c-48u;
  if(c>=65u&&c<=70u)return c-55u;
  if(c>=97u&&c<=102u)return c-87u;
  return 16u;
}
// USA 826EBC88: output zeroed even on failure; cursor published only
// when at least one hex digit is followed by a non-identifier byte.
// Every accumulation is modulo 2^32; source bytes must be readable.
template<class Ops> bool ParseOriginalVmHexToken(std::uint32_t cursor,std::uint32_t out,Ops& ops){
  ops.WriteWord(out,0u);auto p=ops.ReadWord(cursor);
  if(ops.ReadByte(p)!=48u)return false;
  const auto prefix=ops.ReadByte(p+1u);if(prefix!=120u&&prefix!=88u)return false;
  p+=2u;if(OriginalVmHexDigit(ops.ReadByte(p))==16u)return false;
  for(;;++p){const auto digit=OriginalVmHexDigit(ops.ReadByte(p));if(digit==16u)break;
    ops.WriteWord(out,(ops.ReadWord(out)<<4u)+digit);}
  if(OriginalVmIdentifierByte(ops.ReadByte(p)))return false;
  ops.WriteWord(cursor,p);return true;
}
// USA 826EB668: optional sign, decimal digits, same identifier rule.
// Negation is performed only on successful token termination.
template<class Ops> bool ParseOriginalVmDecimalToken(std::uint32_t cursor,std::uint32_t out,Ops& ops){
  ops.WriteWord(out,0u);auto p=ops.ReadWord(cursor);const auto sign=ops.ReadByte(p);
  if(sign==45u||sign==43u)++p;
  const auto digit=[](std::uint32_t c){return c>=48u&&c<=57u;};
  if(!digit(ops.ReadByte(p)))return false;
  for(;digit(ops.ReadByte(p));++p)ops.WriteWord(out,ops.ReadWord(out)*10u+ops.ReadByte(p)-48u);
  if(OriginalVmIdentifierByte(ops.ReadByte(p)))return false;
  ops.WriteWord(cursor,p);if(sign==45u)ops.WriteWord(out,0u-ops.ReadWord(out));return true;
}
// USA 826B3278. Scratch represents original stack+80..88; caller
// provides three nonaliasing words. Hex success with trailing punctuation
// rejects immediately, without attempting decimal. Notify even unchanged.
template<class Ops> bool ParseOriginalVmIntegerValue(std::uint32_t value,std::uint32_t text,std::uint32_t scratch,Ops& ops){
  ops.WriteWord(scratch,text);ops.WriteWord(scratch+8u,0u);ops.WriteWord(scratch+4u,0u);
  const bool hex=ParseOriginalVmHexToken(scratch,scratch+4u,ops);
  if(!hex&&!ParseOriginalVmDecimalToken(scratch,scratch+8u,ops))return false;
  if(ops.ReadByte(ops.ReadWord(scratch)))return false;
  ops.WriteWord(value+12u,ops.ReadWord(scratch+(hex?4u:8u)));NotifyOriginalVmValue(value,ops);return true;
}
// USA 826B3250, 826B3268, 826B3328.
template<class Ops> bool OriginalVmIntegerTruth(std::uint32_t p,Ops& ops){return ops.ReadWord(p+12u)!=0u;}
template<class Ops> void CopyOriginalVmIntegerValue(std::uint32_t p,std::uint32_t source,Ops& ops){
  ops.WriteWord(p+12u,ops.ReadWord(source+12u));NotifyOriginalVmValue(p,ops);
}
template<class Ops> bool EqualOriginalVmIntegerValue(std::uint32_t a,std::uint32_t b,Ops& ops){
  const auto right=ops.CallVmType(ops.ReadWord(ops.ReadWord(b)+44u),b)&255u;
  const auto left=ops.CallVmType(ops.ReadWord(ops.ReadWord(a)+44u),a)&255u;
  return left==right&&ops.ReadWord(a+12u)==ops.ReadWord(b+12u);
}
// USA 826B33A0 / 826B33E0. Both use the existing integer constructor.
template<class Ops> std::uint32_t CreateOriginalVmIntegerValue(Ops& ops){
  const auto p=ops.AllocateVmValue(16u,16u);return p?InitializeOriginalVmScalarValue(p,false,ops):0u;
}
template<class Ops> std::uint32_t ConstructOriginalVmIntegerValue(std::uint32_t p,Ops& ops){
  return p?InitializeOriginalVmScalarValue(p,false,ops):0u;
}
} // namespace hulk::eor::source_fields
