#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 8274EEC8. Big-endian binary64 source -> packed 10-byte extended
// representation: exponent/sign at +0, explicit mantissa at +2/+6.
// Preserve the original intermediate writes during subnormal normalization.
// Input/output must be readable/writable and nonoverlapping.
template<class Ops> void ExtendOriginalVmBinary64(std::uint32_t dst,std::uint32_t src,Ops& ops){
  const auto first=ops.ReadHalf(src);
  const auto high=ops.ReadWord(src),low=ops.ReadWord(src+4u);
  const auto sign=first&0x8000u;
  auto exponent=(first>>4u)&0x7ffu;
  auto hi=(high&0xfffffu)<<11u|(low>>21u),lo=low<<11u;
  if(!exponent&&!hi&&!lo){ops.WriteHalf(dst,sign);ops.WriteWord(dst+2u,0u);ops.WriteWord(dst+6u,0u);return;}
  if(exponent){hi|=0x80000000u;exponent=exponent==0x7ffu?0x7fffu:exponent+15360u;}
  else exponent=15361u;
  ops.WriteWord(dst+6u,lo);ops.WriteWord(dst+2u,hi);
  while(!(hi&0x80000000u)){
    --exponent;hi=(hi<<1u)|(lo>>31u);lo<<=1u;
    ops.WriteWord(dst+6u,lo);ops.WriteWord(dst+2u,hi);
  }
  ops.WriteHalf(dst,sign|exponent);
}
// USA 8275CCF0 zero and exponent-all-ones branches only. Finite nonzero
// values require the original digit generator and are deliberately refused
// before any write. Extended source layout as above, record +0 halfword
// decimal position, +2 sign byte, +3 digit count, +4 NUL-terminated text.
// CopyVmFormatSpecial implements the verified successful bounded copy
// from the original literal. Capacity is exactly 22, nonoverlapping.
template<class Ops> bool BuildOriginalVmSpecialDigits(std::uint32_t src,std::uint32_t record,
    std::uint32_t& result,Ops& ops){
  const auto first=ops.ReadHalf(src),hi=ops.ReadWord(src+2u),lo=ops.ReadWord(src+6u);
  const auto exponent=first&0x7fffu,sign=first&0x8000u;
  if(exponent!=0x7fffu&&(exponent||hi||lo))return false;
  ops.WriteByte(record+2u,sign?45u:32u);
  if(!exponent){
    ops.WriteHalf(record,0u);
    // The original zero branch writes the sign a second time.
    ops.WriteByte(record+2u,sign?45u:32u);
    ops.WriteByte(record+3u,1u);ops.WriteByte(record+5u,0u);ops.WriteByte(record+4u,48u);
    result=1u;return true;
  }
  ops.WriteHalf(record,1u);
  std::uint32_t literal=0x8207f98cu,count=6u;
  if((hi!=0x80000000u||lo)&&!(hi&0x40000000u))literal=0x8207f9a4u;
  else if(sign&&hi==0xc0000000u&&!lo){literal=0x8207f99cu;count=5u;}
  else if(hi==0x80000000u&&!lo){literal=0x8207f994u;count=5u;}
  ops.CopyVmFormatSpecial(record+4u,22u,literal);
  ops.WriteByte(record+3u,count);result=0u;return true;
}
} // namespace hulk::eor::source_fields
