#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 826B46B0. Source table is the original initialized CRC table.
// Identifier normalization differs from attribute-name case folding.
template<class Ops> std::uint32_t HashOriginalScriptMessageName(std::uint32_t text,Ops& ops){
  using U=std::uint32_t;
  U c=ops.ReadByte(text),state=0xffffffffu;
  if(c>=48u&&c<=57u)state=ops.ReadWord(0x82e30ee8u)^0x00ffffffu;
  while(c){
    if(c>=97u&&c<=122u)c-=32u;
    else if(!((c>=65u&&c<=90u)||(c>=48u&&c<=57u)))c=95u;
    state=(state>>8u)^ops.ReadWord(0x82e30c68u+4u*((state&255u)^c));
    c=ops.ReadByte(++text);
  }
  return ~state;
}
} // namespace hulk::eor::source_fields
