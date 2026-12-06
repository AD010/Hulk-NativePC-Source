#pragma once
#include <bit>
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 8275CEB8..8275CF30: initial decimal exponent estimate from the
// unsigned extended exponent and the most significant mantissa byte.
// Finite normalized extended representation (sign stripped by caller).
inline std::int32_t EstimateOriginalVmDecimalPosition(std::uint32_t exponent,std::uint32_t high){
  const auto n=exponent*19728u+((std::rotl(high,9)&0x1feu)+(exponent>>8u))*77u+0xecbced0cu;
  return std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(n>>16u));
}
// USA 8275D650..8275D948, finite digit extraction after original scaling.
// Input mantissa is explicit 80 bits, normalized to [0.1,1) by the
// preceding scaling code (exponent 0x3ffb..0x3ffe). The preceding sign
// publication is part of the caller contract. Positive requested digits,
// bounded signed decimal position and 26 writable record bytes required.
// Refuse unsupported inputs before changing the record. Scaling itself
// is deliberately outside this function, not a host float approximation.
template<class Ops> bool ExtractOriginalVmScaledDecimal(std::uint32_t exponent,
    std::uint32_t high,std::uint32_t low,std::uint32_t extra,std::int32_t position,
    std::int32_t requested,bool fixed,bool negative,std::uint32_t record,Ops& ops){
  if(exponent<0x3ffbu||exponent>0x3ffeu||!(high&0x80000000u)||extra>65535u||
     position<-5000||position>5000||requested<1||requested>5000)return false;
  ops.WriteHalf(record,static_cast<std::uint32_t>(position)&65535u);
  const auto zero=[&](){ops.WriteHalf(record,0u);ops.WriteByte(record+2u,negative?45u:32u);};
  if(fixed){requested+=position;if(requested<=0){zero();ops.WriteByte(record+3u,1u);ops.WriteByte(record+5u,0u);ops.WriteByte(record+4u,48u);return true;}}
  if(requested>21)requested=21;
  // Private 96-bit work area: exponent cleared, mantissa shifted left
  // eight bits, then right by 0x3ffe-exponent. Three 32-bit limbs keep
  // this portable to MSVC without a compiler-specific 128-bit type.
  std::uint32_t a=high>>8u,b=(high<<24u)|(low>>8u),c=(low<<24u)|(extra<<8u);
  const auto shift=0x3ffeu-exponent;
  if(shift){c=(c>>shift)|(b<<(32u-shift));b=(b>>shift)|(a<<(32u-shift));a>>=shift;}
  const auto first=record+4u;auto out=first;
  for(std::int32_t i=0;i<=requested;++i){
    const auto z=std::uint64_t{c}*10u;c=static_cast<std::uint32_t>(z);
    const auto y=std::uint64_t{b}*10u+(z>>32u);b=static_cast<std::uint32_t>(y);
    a=a*10u+static_cast<std::uint32_t>(y>>32u);
    ops.WriteByte(out++,48u+(a>>24u));a&=0xffffffu;
  }
  const auto guard=ops.ReadByte(--out);auto p=out-1u;
  if(guard>=53u){
    while(p>=first&&ops.ReadByte(p)==57u){ops.WriteByte(p,48u);--p;}
    if(p<first){++p;ops.WriteHalf(record,(ops.ReadHalf(record)+1u)&65535u);}
    ops.WriteByte(p,ops.ReadByte(p)+1u);
  }else{
    while(p>=first&&ops.ReadByte(p)==48u)--p;
    if(p<first){zero();ops.WriteByte(record+5u,0u);ops.WriteByte(first,48u);ops.WriteByte(record+3u,1u);return true;}
  }
  const auto count=p-first+1u;ops.WriteByte(record+3u,count);ops.WriteByte(first+count,0u);return true;
}
} // namespace hulk::eor::source_fields
