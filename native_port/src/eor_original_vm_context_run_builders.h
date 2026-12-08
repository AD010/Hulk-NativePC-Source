#pragma once
#include "eor_original_input_axes.h"
#include <cmath>
#include <concepts>
#include <optional>

namespace hulk::eor::source_fields {
// Source-width private scratch, distinct from live game fields. Output
// vector is x/y/z; axes scratch stores x/z/y as in 821CD210.
struct OriginalRunScratch {std::uint32_t result,axes,raw;};
// USA 821CD210. Original owner+920 bypass, and source order of all
// floating-point operations. CRT sin/cos are explicit double boundaries
// (82738910/827389E0), rounded to float at the original frsp. Valid finite
// binary32 input and intermediates, round-to-nearest, no fast-math.
template<class Ops> void ReadOriginalBruceMovement(std::uint32_t owner,std::uint32_t mode,OriginalRunScratch s,Ops& ops){
  using U=std::uint32_t;
  const auto f=[&](U a){return std::bit_cast<float>(ops.ReadWord(a));};
  const auto w=[&](U a,float v){ops.WriteWord(a,std::bit_cast<U>(v));};
  if(ops.ReadByte(owner+920u)){
    const auto x=ops.ReadWord(0x82e67ee0u),y=ops.ReadWord(0x82e67ee4u);
    ops.WriteWord(s.result,x);const auto z=ops.ReadWord(0x82e67ee8u);
    ops.WriteWord(s.result+4u,y);ops.WriteWord(s.result+8u,z);return;
  }
  const auto input=ops.ReadWord(owner+948u);const bool raw_mode=(mode&255u)!=0u;
  const auto zero=f(0x820005a0u);
  w(s.axes,zero);w(s.axes+8u,zero);w(s.axes+4u,zero);
  ReadOriginalMovementAxes(input,raw_mode?1u:0u,s.axes,s.axes+8u,s.axes+4u,s.raw,ops);
  if(!raw_mode){
    const auto state=f(owner+1152u),sentinel=f(0x820005d0u);
    if(state!=sentinel){
      const auto threshold=f(0x8200240cu),one=f(0x82000428u);
      float blend=one;
      if(state>threshold){
        const float delta=f(0x82000ce8u)-state,limit=f(0x8200122cu);
        const float clamped=delta<zero?zero:delta>limit?limit:delta;
        const float angle=clamped*f(0x82002408u);
        const float sine=static_cast<float>(ops.CallOriginalMovementSin(static_cast<double>(angle)));
        blend=sine*f(0x820011fcu);
      }
      float x=f(s.axes),z=f(s.axes+4u);
      const float magnitude=std::sqrt(std::fma(z,z,x*x));
      if(magnitude!=zero){const auto inv=one/magnitude;x=inv*x;z=inv*z;}
      const auto deadzone=f(0x82001538u);
      if((x<zero?-x:x)<deadzone&&(z<zero?-z:z)<deadzone){x=zero;z=one;}
      const float sn=static_cast<float>(ops.CallOriginalMovementSin(static_cast<double>(f(owner+1156u))));
      const float cs=static_cast<float>(ops.CallOriginalMovementCos(static_cast<double>(f(owner+1156u))));
      const float zs=sn*z,remaining=one-blend,zc=cs*z;
      const float rx=std::fma(cs,x,-zs),rz=std::fma(sn,x,zc)*blend;
      const float cblend=rx*blend;
      const auto weight=remaining<zero?zero:remaining>one?one:remaining;
      const float sx=f(s.axes),sy=f(s.axes+8u);
      const float outx=std::fma(weight,sx,cblend);
      const float sz=f(s.axes+4u);
      w(s.result,outx);w(s.result+4u,weight*sy);w(s.result+8u,std::fma(weight,sz,rz));
      return;
    }
  }
  const auto x=ops.ReadWord(s.axes),y=ops.ReadWord(s.axes+8u),z=ops.ReadWord(s.axes+4u);
  ops.WriteWord(s.result,x);ops.WriteWord(s.result+4u,y);ops.WriteWord(s.result+8u,z);
}
// USA 822099D0/82209A98/82209C30 and their exact registration thunks.
// Re-read frame+4 after input (callbacks can replace the result object).
// The original input device and reference lifetime must be valid.
// Live integration requires the explicit scratch and service capabilities.
template<class Ops> bool TryBuildOriginalContextRun(std::uint32_t method,std::uint32_t frame,OriginalRunScratch s,Ops& ops){
  using U=std::uint32_t;
  switch(method){
    case 0x82132320u:case 0x822099d0u:
    case 0x82114f90u:case 0x82209a98u:
    case 0x8217bb00u:case 0x82209c30u:break;
    default:return false;
  }
  const auto attr=ops.ReadWord(frame+4u),owner=ops.ReadWord(frame+12u);
  ops.WriteByte(attr+12u,0u);ReadOriginalBruceMovement(owner,0u,s,ops);
  const auto f=[&](U a){return std::bit_cast<float>(ops.ReadWord(a));};
  const float x=f(s.result),y=f(s.result+4u),z=f(s.result+8u);
  const float norm=std::fma(z,z,std::fma(y,y,x*x));
  const bool run=norm>f(0x82002454u);
  ops.WriteByte(ops.ReadWord(frame+4u)+12u,run?1u:0u);return true;
}
// Host-side composition gate: source scratch must be disjoint, writable
// and exclusively live until the synchronous handler returns. Missing
// capabilities/reservation reject before mutation, unlike a null game ABI.
template<class Ops> bool TryBuildOriginalContextRun(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  switch(method){
    case 0x82132320u:case 0x822099d0u:
    case 0x82114f90u:case 0x82209a98u:
    case 0x8217bb00u:case 0x82209c30u:break;
    default:return false;
  }
  if constexpr(requires(U a,OriginalRunScratch s,double v){
    {ops.AcquireOriginalRunScratch()} -> std::same_as<std::optional<OriginalRunScratch>>;
    ops.ReleaseOriginalRunScratch(s);ops.ReadWord(a);ops.ReadByte(a);ops.WriteWord(a,a);ops.WriteByte(a,a);
    {ops.CallOriginalInputWord(a,a)} -> std::convertible_to<U>;
    ops.CallOriginalInputAxes(a,a,a,a,a,a);ops.RetainOriginalMovementDescriptor(a);ops.ReleaseOriginalMovementDescriptor(a);
    {ops.CallOriginalMovementSin(v)} -> std::convertible_to<double>;
    {ops.CallOriginalMovementCos(v)} -> std::convertible_to<double>;
  }){
    const auto s=ops.AcquireOriginalRunScratch();if(!s)return false;
    const auto ok=TryBuildOriginalContextRun(method,frame,*s,ops);ops.ReleaseOriginalRunScratch(*s);return ok;
  }else return false;
}
} // namespace hulk::eor::source_fields
