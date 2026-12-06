#pragma once
#include "eor_original_vm_vector_value.h"

namespace hulk::eor::source_fields {
// USA 826C41D8: optional opening bracket, signed-byte whitespace
// (nonzero bytes <=32 or >=128), optional commas. The original accepts
// trailing text after exactly count components and leaves partial output
// on failure. Scratch consists of three nonaliasing source words.
template<class Ops> bool ParseOriginalVmVectorComponents(std::uint32_t text,
    std::uint32_t count,std::uint32_t out,std::uint32_t scratch,Ops& ops){
  auto p=text;
  const auto skip=[&](){for(;;){const auto c=ops.ReadByte(p);if(!c||(c>32u&&c<128u))break;++p;}};
  skip();if(ops.ReadByte(p)==91u){++p;skip();}
  std::uint32_t n=0;
  while(ops.ReadByte(p)&&n<count){
    ops.WriteWord(scratch,p);
    std::uint32_t bits;
    if(ParseOriginalVmFloatToken(scratch,scratch+4u,ops))bits=ops.ReadWord(scratch+4u);
    else if(ParseOriginalVmDecimalToken(scratch,scratch+8u,ops))bits=std::bit_cast<std::uint32_t>(static_cast<float>(std::bit_cast<std::int32_t>(ops.ReadWord(scratch+8u))));
    else return false;
    ops.WriteWord(out+4u*n,bits);++n;p=ops.ReadWord(scratch);skip();
    if(ops.ReadByte(p)==44u){++p;skip();}
  }
  return n==count;
}
// 826C4338 / 826EE060 stage components before publishing. Scratch
// needs seven words, distinct from object and input. Private scratch
// writes are not part of the caller-visible original contract.
template<class Ops> bool ParseOriginalVmVectorValue(std::uint32_t value,
    std::uint32_t text,bool four,std::uint32_t scratch,Ops& ops){
  const auto count=four?4u:3u,offset=four?16u:12u;
  if(!ParseOriginalVmVectorComponents(text,count,scratch+12u,scratch,ops))return false;
  for(std::uint32_t i=0;i<count;++i)ops.WriteWord(value+offset+4u*i,ops.ReadWord(scratch+12u+4u*i));
  NotifyOriginalVmValue(value,ops);return true;
}
// 826C43A8; signed zero is false, unordered values are true.
template<class Ops> bool OriginalVmVector3Truth(std::uint32_t p,Ops& ops){
  for(auto offset=12u;offset<24u;offset+=4u)if(ops.ReadWord(p+offset)&0x7fffffffu)return true;
  return false;
}
// 826C43E8 / 826EE110. Four-component path performs two 64-bit
// transfers; read both words of each pair before either write.
// Valid objects, no partial object alias; signaling NaNs unvalidated
// for the three-component floating load/store path.
template<class Ops> void CopyOriginalVmVectorValue(std::uint32_t p,std::uint32_t source,bool four,Ops& ops){
  if(four){for(auto offset=16u;offset<32u;offset+=8u){const auto a=ops.ReadWord(source+offset),b=ops.ReadWord(source+offset+4u);ops.WriteWord(p+offset,a);ops.WriteWord(p+offset+4u,b);}}
  else for(auto offset=12u;offset<24u;offset+=4u)ops.WriteWord(p+offset,ops.ReadWord(source+offset));
  NotifyOriginalVmValue(p,ops);
}
// 826C4408 compares type tokens in right-then-left order; the original
// vector4 vtable uses base 826B20E0, an unconditional false result.
template<class Ops> bool EqualOriginalVmVector3Value(std::uint32_t p,std::uint32_t source,Ops& ops){
  const auto right=ops.CallVmType(ops.ReadWord(ops.ReadWord(source)+44u),source)&255u;
  const auto left=ops.CallVmType(ops.ReadWord(ops.ReadWord(p)+44u),p)&255u;
  if(left!=right)return false;
  for(auto offset=12u;offset<24u;offset+=4u)if(std::bit_cast<float>(ops.ReadWord(p+offset))!=std::bit_cast<float>(ops.ReadWord(source+offset)))return false;
  return true;
}
inline bool EqualOriginalVmVector4Value(){return false;}
// 826C44B0/826C44F0 and 826EE130/826EE170.
template<class Ops> std::uint32_t CreateOriginalVmVectorValue(bool four,Ops& ops){const auto n=four?32u:24u;const auto p=ops.AllocateVmValue(n,n);return p?InitializeOriginalVmVectorValue(p,four,ops):0u;}
template<class Ops> std::uint32_t ConstructOriginalVmVectorValue(std::uint32_t p,bool four,Ops& ops){return p?InitializeOriginalVmVectorValue(p,four,ops):0u;}
} // namespace hulk::eor::source_fields
