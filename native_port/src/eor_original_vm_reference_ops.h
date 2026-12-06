#pragma once
#include "eor_original_vm_float_ops.h"
#include <array>

namespace hulk::eor::source_fields {
// USA 826B46B0. All 256 original table words at 82E30C68 match
// this reflected polynomial. Nonalphanumeric bytes become underscore;
// leading digit uses the distinct original seed 0xd6295c17.
constexpr std::array<std::uint32_t,256> OriginalVmIdentifierTable(){
  std::array<std::uint32_t,256> table{};
  for(std::uint32_t i=0;i<256u;++i){auto v=i;for(unsigned j=0;j<8u;++j)v=(v>>1u)^((v&1u)?0xedb88320u:0u);table[i]=v;}
  return table;
}
inline constexpr auto kOriginalVmIdentifierTable=OriginalVmIdentifierTable();
template<class Ops> std::uint32_t HashOriginalVmIdentifierSpan(std::uint32_t text,std::uint32_t length,Ops& ops){
  const auto first=length?ops.ReadByte(text):0u;
  auto state=first>=48u&&first<=57u?0xd6295c17u:0xffffffffu;
  for(std::uint32_t i=0;i<length;++i){auto c=ops.ReadByte(text+i);
    if(!c)break;
    if(c>=97u&&c<=122u)c-=32u;
    else if(!((c>=65u&&c<=90u)||(c>=48u&&c<=57u)))c=95u;
    state=(state>>8u)^kOriginalVmIdentifierTable[(state^c)&255u];
  }
  return ~state;
}
template<class Ops> std::uint32_t HashOriginalVmIdentifier(std::uint32_t text,Ops& ops){
  std::uint32_t length=0;while(ops.ReadByte(text+length))++length;
  return HashOriginalVmIdentifierSpan(text,length,ops);
}
// USA 826EB920: initial ASCII letter or underscore, then identifier bytes.
template<class Ops> std::uint32_t OriginalVmIdentifierLength(std::uint32_t text,Ops& ops){
  const auto c=ops.ReadByte(text);
  if(!((c>=65u&&c<=90u)||(c>=97u&&c<=122u)||c==95u))return 0u;
  std::uint32_t length=1u;while(OriginalVmIdentifierByte(ops.ReadByte(text+length)))++length;
  return length;
}
// 826EBDF8. Deliberately avoids the temporary heap allocation/copy of
// quoted text. Equivalent token result for valid readable inputs and
// successful original temporary allocation; no allocation-failure or
// private allocation trace equivalence. 'nothing' uses ASCII comparison.
template<class Ops> bool ParseOriginalVmReferenceToken(std::uint32_t cursor,std::uint32_t out,Ops& ops){
  const auto text=ops.ReadWord(cursor);
  if(ops.ReadByte(text)==39u){
    auto p=text+1u;while(ops.ReadByte(p)&&ops.ReadByte(p)!=39u)++p;
    if(ops.ReadByte(p)!=39u)return false;
    ops.WriteWord(out,HashOriginalVmIdentifierSpan(text+1u,p-text-1u,ops));ops.WriteWord(cursor,p+1u);return true;
  }
  if(OriginalVmIdentifierLength(text,ops)!=7u)return false;
  constexpr char nothing[]="nothing";
  for(std::uint32_t i=0;i<7u;++i){auto c=ops.ReadByte(text+i);if(c>=65u&&c<=90u)c+=32u;if(c!=static_cast<std::uint32_t>(nothing[i]))return false;}
  ops.WriteWord(cursor,text+7u);ops.WriteWord(out,0u);return true;
}
// USA 826C6CF0: four private scratch words normalized to caller storage.
// Reference identifier changes independently of the owned pointer +16.
// On a successful token followed by extra characters, reject immediately.
template<class Ops> bool ParseOriginalVmReferenceValue(std::uint32_t value,std::uint32_t text,std::uint32_t scratch,Ops& ops){
  ops.WriteWord(scratch,text);ops.WriteWord(scratch+4u,0u);ops.WriteWord(scratch+12u,0u);ops.WriteWord(scratch+8u,0u);
  std::uint32_t offset;
  if(ParseOriginalVmReferenceToken(scratch,scratch+4u,ops))offset=4u;
  else if(ParseOriginalVmHexToken(scratch,scratch+8u,ops))offset=8u;
  else if(ParseOriginalVmDecimalToken(scratch,scratch+12u,ops))offset=12u;
  else return false;
  if(ops.ReadByte(ops.ReadWord(scratch)))return false;
  ops.WriteWord(value+12u,ops.ReadWord(scratch+offset));NotifyOriginalVmValue(value,ops);return true;
}
// 826C6CB8 and 826C6DD0. No owner callback on comparison.
template<class Ops> bool OriginalVmReferenceTruth(std::uint32_t p,Ops& ops){return ops.ReadWord(p+12u)!=0u;}
template<class Ops> bool EqualOriginalVmReferenceValue(std::uint32_t a,std::uint32_t b,Ops& ops){
  const auto right=ops.CallVmType(ops.ReadWord(ops.ReadWord(b)+44u),b)&255u;
  const auto left=ops.CallVmType(ops.ReadWord(ops.ReadWord(a)+44u),a)&255u;
  return left==right&&ops.ReadWord(a+12u)==ops.ReadWord(b+12u);
}
} // namespace hulk::eor::source_fields
