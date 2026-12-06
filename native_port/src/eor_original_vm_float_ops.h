#pragma once
#include "eor_original_vm_integer_value.h"
#include "eor_original_vm_numeric_reference.h"
#include <cmath>

namespace hulk::eor::source_fields {
// USA 826EB758. Requires binary32 round-to-nearest-even, gradual
// underflow, no fast-math. Original has separate integer/fraction
// accumulators and single-precision fused multiply-add operations.
// A point or f/F suffix is mandatory (digits are not mandatory).
template<class Ops> bool ParseOriginalVmFloatToken(std::uint32_t cursor,std::uint32_t out,Ops& ops){
  ops.WriteWord(out,0u);auto p=ops.ReadWord(cursor);
  const auto sign=ops.ReadByte(p);if(sign==43u||sign==45u)++p;
  const auto digit=[](std::uint32_t c){return c>=48u&&c<=57u;};
  float integer=0.0f,fraction=0.0f;
  while(digit(ops.ReadByte(p))){integer=std::fma(integer,10.0f,static_cast<float>(ops.ReadByte(p)-48u));++p;}
  const bool point=ops.ReadByte(p)==46u;
  if(point){++p;float scale=std::bit_cast<float>(0x3dcccccdu);
    while(digit(ops.ReadByte(p))){fraction=std::fma(static_cast<float>(ops.ReadByte(p)-48u),scale,fraction);scale*=std::bit_cast<float>(0x3dcccccdu);++p;}}
  const auto c=ops.ReadByte(p);const bool suffix=c==70u||c==102u;if(suffix)++p;
  if((!point&&!suffix)||OriginalVmIdentifierByte(ops.ReadByte(p)))return false;
  const auto bits=std::bit_cast<std::uint32_t>(fraction+integer);
  ops.WriteWord(out,bits);ops.WriteWord(cursor,p);
  if(sign==45u)ops.WriteWord(out,bits^0x80000000u);
  return true;
}
// USA 826B2D48. Decimal fallback sees the current cursor, including
// advancement by a successful float token followed by punctuation.
// Scratch is three nonaliasing caller-owned words; private conversion
// temporary at original stack+96 has no caller-visible effects.
template<class Ops> bool ParseOriginalVmFloatValue(std::uint32_t value,std::uint32_t text,std::uint32_t scratch,Ops& ops){
  ops.WriteWord(scratch+4u,0u);ops.WriteWord(scratch,text);ops.WriteWord(scratch+8u,0u);
  std::uint32_t bits;
  if(ParseOriginalVmFloatToken(scratch,scratch+4u,ops)&&!ops.ReadByte(ops.ReadWord(scratch)))bits=ops.ReadWord(scratch+4u);
  else{
    if(!ParseOriginalVmDecimalToken(scratch,scratch+8u,ops)||ops.ReadByte(ops.ReadWord(scratch)))return false;
    bits=std::bit_cast<std::uint32_t>(static_cast<float>(std::bit_cast<std::int32_t>(ops.ReadWord(scratch+8u))));
  }
  ops.WriteWord(value+12u,bits);NotifyOriginalVmValue(value,ops);return true;
}
// USA 826B2D10 / 826B2D38 / 826B2E10. Signed zero compares equal;
// unordered values compare unequal. Copy is bit-preserving for finite
// numbers, infinities and quiet NaNs; signaling NaNs not validated.
template<class Ops> bool OriginalVmFloatTruth(std::uint32_t p,Ops& ops){return (ops.ReadWord(p+12u)&0x7fffffffu)!=0u;}
template<class Ops> void CopyOriginalVmFloatValue(std::uint32_t p,std::uint32_t source,Ops& ops){ops.WriteWord(p+12u,ops.ReadWord(source+12u));NotifyOriginalVmValue(p,ops);}
template<class Ops> bool EqualOriginalVmFloatValue(std::uint32_t a,std::uint32_t b,Ops& ops){
  const auto right=ops.CallVmType(ops.ReadWord(ops.ReadWord(b)+44u),b)&255u;
  const auto left=ops.CallVmType(ops.ReadWord(ops.ReadWord(a)+44u),a)&255u;
  return left==right&&std::bit_cast<float>(ops.ReadWord(a+12u))==std::bit_cast<float>(ops.ReadWord(b+12u));
}
// USA 826C6EE0. If source has no owned object, destination retains its
// own. Otherwise release destination, reload source, clone slot +36.
// Original does not protect self-assignment with a non-null owner.
// Valid distinct source/destination and callback lifetime required.
template<class Ops> void CopyOriginalVmReferenceValue(std::uint32_t p,std::uint32_t source,Ops& ops){
  ops.WriteWord(p+12u,ops.ReadWord(source+12u));
  if(ops.ReadWord(source+16u)){
    if(const auto owned=ops.ReadWord(p+16u)){ops.CallVmOwnedRelease(ops.ReadWord(ops.ReadWord(owned)),owned);ops.WriteWord(p+16u,0u);}
    const auto owned=ops.ReadWord(source+16u);
    ops.WriteWord(p+16u,ops.CallVmOwnedClone(ops.ReadWord(ops.ReadWord(owned)+36u),owned));
  }
  NotifyOriginalVmValue(p,ops);
}
// USA 826B2E90/826B2ED0 and 826C6E50/826C6E90.
template<class Ops> std::uint32_t CreateOriginalVmFloatValue(Ops& ops){const auto p=ops.AllocateVmValue(16u,16u);return p?InitializeOriginalVmFloatValue(p,ops):0u;}
template<class Ops> std::uint32_t ConstructOriginalVmFloatValue(std::uint32_t p,Ops& ops){return p?InitializeOriginalVmFloatValue(p,ops):0u;}
template<class Ops> std::uint32_t CreateOriginalVmReferenceValue(Ops& ops){const auto p=ops.AllocateVmValue(20u,20u);return p?InitializeOriginalVmReferenceValue(p,ops):0u;}
template<class Ops> std::uint32_t ConstructOriginalVmReferenceValue(std::uint32_t p,Ops& ops){return p?InitializeOriginalVmReferenceValue(p,ops):0u;}
} // namespace hulk::eor::source_fields
