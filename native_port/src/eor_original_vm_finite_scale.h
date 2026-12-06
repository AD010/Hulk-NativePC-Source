#pragma once
#include "eor_original_vm_finite_decimal.h"
#include <array>

namespace hulk::eor::source_fields {
struct OriginalVmExtended80{std::uint32_t exponent,high,low,extra;};
// Independently generated from exact rational powers of ten, rounded to
// 80 significant bits, verified against both original tables after their
// original correction of the 64-bit rounded mantissa. Three base-8 groups
// suffice for all finite binary64 values (including subnormal inputs).
inline constexpr std::array<OriginalVmExtended80,21> kOriginalVmPositiveFactors{{
  {0x4002u,0xa0000000u,0x00000000u,0x0000u},
  {0x4005u,0xc8000000u,0x00000000u,0x0000u},
  {0x4008u,0xfa000000u,0x00000000u,0x0000u},
  {0x400cu,0x9c400000u,0x00000000u,0x0000u},
  {0x400fu,0xc3500000u,0x00000000u,0x0000u},
  {0x4012u,0xf4240000u,0x00000000u,0x0000u},
  {0x4016u,0x98968000u,0x00000000u,0x0000u},
  {0x4019u,0xbebc2000u,0x00000000u,0x0000u},
  {0x4034u,0x8e1bc9bfu,0x04000000u,0x0000u},
  {0x404eu,0xd3c21bceu,0xcceda100u,0x0000u},
  {0x4069u,0x9dc5ada8u,0x2b70b59du,0xf020u},
  {0x4083u,0xeb194f8eu,0x1ae525fdu,0x5dd0u},
  {0x409eu,0xaf298d05u,0x0e4395d6u,0x9671u},
  {0x40b9u,0x82818f12u,0x81ed449fu,0xbff9u},
  {0x40d3u,0xc2781f49u,0xffcfa6d5u,0x3cbfu},
  {0x41a8u,0x93ba47c9u,0x80e98cdfu,0xc66fu},
  {0x427cu,0xe070f78du,0x3927556au,0x85bcu},
  {0x4351u,0xaa7eebfbu,0x9df9de8du,0xddbcu},
  {0x4426u,0x81842f29u,0xf2cce375u,0xe6a1u},
  {0x44fau,0xc4c5e310u,0xaef8aa17u,0x1028u},
  {0x45cfu,0x957a4ae1u,0xebf7f3d3u,0xa7ebu},
}};
inline constexpr std::array<OriginalVmExtended80,21> kOriginalVmNegativeFactors{{
  {0x3ffbu,0xccccccccu,0xccccccccu,0xcccdu},
  {0x3ff8u,0xa3d70a3du,0x70a3d70au,0x3d71u},
  {0x3ff5u,0x83126e97u,0x8d4fdf3bu,0x645au},
  {0x3ff1u,0xd1b71758u,0xe219652bu,0xd3c3u},
  {0x3feeu,0xa7c5ac47u,0x1b478423u,0x0fd0u},
  {0x3febu,0x8637bd05u,0xaf6c69b5u,0xa640u},
  {0x3fe7u,0xd6bf94d5u,0xe57a42bcu,0x3d33u},
  {0x3fe4u,0xabcc7711u,0x8461cefcu,0xfdc2u},
  {0x3fc9u,0xe69594beu,0xc44de15bu,0x4c2fu},
  {0x3fafu,0x9abe14cdu,0x44753b52u,0xc492u},
  {0x3f94u,0xcfb11eadu,0x453994bau,0x67deu},
  {0x3f7au,0x8b61313bu,0xbabce2c6u,0x2324u},
  {0x3f5fu,0xbb127c53u,0xb17ec159u,0x5561u},
  {0x3f44u,0xfb158592u,0xbe068d2eu,0xeed7u},
  {0x3f2au,0xa87fea27u,0xa539e9a5u,0x3f24u},
  {0x3e55u,0xddd0467cu,0x64bce4a0u,0xac7du},
  {0x3d81u,0x91ff8377u,0x5423cc06u,0x7b63u},
  {0x3cacu,0xc0314325u,0x637a1939u,0xfa91u},
  {0x3bd7u,0xfd00b897u,0x478238d0u,0x8921u},
  {0x3b03u,0xa686e3e8u,0xb11b0857u,0x88dcu},
  {0x3a2eu,0xdb377599u,0xb6074244u,0x84c6u},
}};
// 8275D06C..8275D2C4 / 8275D3D8..8275D634, normal positive finite
// operands only. The original computes just the top five diagonals of
// the 16-bit product (omits lower partial products), then normalizes and
// rounds its 96-bit intermediate to 80 bits, ties to even.
inline bool MultiplyOriginalVmExtendedNormal(OriginalVmExtended80 a,OriginalVmExtended80 b,OriginalVmExtended80& out){
  if(!a.exponent||a.exponent>=0x7fffu||!b.exponent||b.exponent>=0x7fffu||
     !(a.high&0x80000000u)||!(b.high&0x80000000u)||a.extra>65535u||b.extra>65535u)return false;
  auto exponent=static_cast<std::int32_t>(a.exponent+b.exponent)-16382;
  if(exponent<2||exponent>=32767)return false;
  const std::array<std::uint32_t,5> x{a.high>>16u,a.high&65535u,a.low>>16u,a.low&65535u,a.extra};
  const std::array<std::uint32_t,5> y{b.high>>16u,b.high&65535u,b.low>>16u,b.low&65535u,b.extra};
  std::array<std::uint32_t,6> w{};std::uint64_t carry=0;
  for(int k=4;k>=0;--k){
    auto sum=carry;for(int i=0;i<=k;++i)sum+=std::uint64_t{x[i]}*y[k-i];
    w[k+1]=static_cast<std::uint32_t>(sum)&65535u;carry=sum>>16u;
  }
  w[0]=static_cast<std::uint32_t>(carry);
  if(!(w[0]&0x8000u)){
    --exponent;for(unsigned i=0;i<6u;++i)w[i]=((w[i]<<1u)|(i<5u?w[i+1u]>>15u:0u))&65535u;
  }
  if(w[5]>32768u||(w[5]==32768u&&(w[4]&1u))){
    int i=4;for(;i>=0&&w[i]==65535u;--i)w[i]=0;
    if(i<0){w[0]=32768u;++exponent;}else ++w[i];
  }
  if(exponent>=32767)return false;
  out={static_cast<std::uint32_t>(exponent),(w[0]<<16u)|w[1],(w[2]<<16u)|w[3],w[4]};return true;
}
// 8275CEB8..8275D650. Normalized extension of a nonzero finite binary64,
// exponent 15309..17406, explicit top bit and no extra mantissa bits.
// Zero/special classes remain with the separate verified branch.
inline bool ScaleOriginalVmBinary64Digits(OriginalVmExtended80 input,OriginalVmExtended80& scaled,std::int32_t& position){
  if(input.exponent<15309u||input.exponent>17406u||!(input.high&0x80000000u)||input.extra)return false;
  auto p=EstimateOriginalVmDecimalPosition(input.exponent,input.high);
  auto power=static_cast<std::uint32_t>(p<0?-p:p);if(power>=512u)return false;
  const auto& factors=p<0?kOriginalVmPositiveFactors:kOriginalVmNegativeFactors;
  auto result=input;unsigned group=0;
  for(;power;power>>=3u,++group){
    const auto digit=power&7u;if(digit&&!MultiplyOriginalVmExtendedNormal(result,factors[group*7u+digit-1u],result))return false;
  }
  if(result.exponent>=0x3fffu){++p;if(!MultiplyOriginalVmExtendedNormal(result,{0x3ffbu,0xccccccccu,0xccccccccu,0xccccu},result))return false;}
  if(result.exponent<0x3ffbu||result.exponent>0x3ffeu)return false;
  scaled=result;position=p;return true;
}
// Complete finite digit-record path for normalized binary64 input, not
// arbitrary extended exponent ranges, special values or CRT wrappers.
// Validate all preconditions before publishing the sign.
template<class Ops> bool BuildOriginalVmFiniteDigits(OriginalVmExtended80 input,std::int32_t requested,bool fixed,bool negative,std::uint32_t record,Ops& ops){
  OriginalVmExtended80 scaled{};std::int32_t position=0;
  if(requested<1||requested>5000||!ScaleOriginalVmBinary64Digits(input,scaled,position))return false;
  ops.WriteByte(record+2u,negative?45u:32u);
  return ExtractOriginalVmScaledDecimal(scaled.exponent,scaled.high,scaled.low,scaled.extra,position,requested,fixed,negative,record,ops);
}
} // namespace hulk::eor::source_fields
