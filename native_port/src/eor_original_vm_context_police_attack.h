#pragma once
#include "eor_original_vm_context_spatial_builders.h"
#include <concepts>
#include <initializer_list>
#include <optional>

namespace hulk::eor::source_fields {
// Original private scratch: 64-byte socket matrix, two independent
// 12-byte vectors (start/end), 20-byte filter, 76-byte collision output.
// Padding not initialized by the original is left untouched.
struct OriginalPoliceAttackScratch {std::uint32_t matrix,start,end,filter,hit;};
// USA 82462310/82462378/825F6938/82463CE8. The two spatial resolvers
// are distinct. Virtual372 writes the socket matrix, then the source
// owner+8 secondary vtable slot4 performs the original collision query.
// A hit is accepted only when its object equals virtual408's target.
// Valid live original objects and finite binary32 inputs/intermediates.
template<class Ops> bool CanOriginalPoliceAttack(std::uint32_t owner,OriginalPoliceAttackScratch s,Ops& ops){
  using U=std::uint32_t;
  const auto f=[&](U a){return std::bit_cast<float>(ops.ReadWord(a));};
  const auto w=[&](U a,float v){ops.WriteWord(a,std::bit_cast<U>(v));};
  const float fx=f(owner+64u),fy=f(owner+68u),fz=f(owner+72u);
  const auto target=ReadOriginalContextTargetPosition(owner,ops);
  const float ox=f(owner+80u),oz=f(owner+88u),oy=f(owner+84u);
  float dx=target.x-ox,dy=target.y-oy,dz=target.z-oz;
  const auto zero=f(0x820005a0u);
  const float len=std::sqrt(std::fma(dz,dz,std::fma(dx,dx,dy*dy)));
  if(len!=zero){const float inv=f(0x82000428u)/len;dx*=inv;dy*=inv;dz*=inv;}
  const float dot=std::fma(dx,fx,std::fma(dz,fz,dy*fy));
  if(!(dot>f(owner+1376u)))return false;
  const auto timer=f(owner+1408u),timer_zero=f(0x820005a0u);
  if(timer>timer_zero)return false;
  const auto body=ops.ReadWord(owner+1020u);
  ops.CallOriginalPoliceSocket(ops.ReadWord(ops.ReadWord(body)+372u),body,0x105f122du,s.matrix);
  ops.WriteWord(s.start,ops.ReadWord(s.matrix+48u));ops.WriteWord(s.start+4u,ops.ReadWord(s.matrix+52u));ops.WriteWord(s.start+8u,ops.ReadWord(s.matrix+56u));
  const auto center=ReadOriginalSpatialTargetCenter(owner,ops);
  w(s.end,center.x);w(s.end+4u,center.y);w(s.end+8u,center.z);
  ops.WriteWord(s.filter,0x00180005u);ops.WriteWord(s.filter+16u,owner);
  ops.WriteWord(s.filter+4u,0u);ops.WriteWord(s.filter+8u,0u);
  ops.WriteByte(s.filter+12u,0u);ops.WriteByte(s.filter+13u,1u);ops.WriteByte(s.filter+14u,0u);
  w(s.hit+16u,timer_zero);ops.WriteByte(s.filter+12u,1u);
  w(s.hit+20u,timer_zero);ops.WriteWord(s.hit+56u,0u);
  w(s.hit+24u,timer_zero);ops.WriteByte(s.hit+68u,0u);
  w(s.hit+28u,timer_zero);ops.WriteWord(s.hit+60u,0u);ops.WriteWord(s.hit+64u,0xffffffffu);
  w(s.hit+32u,timer_zero);w(s.hit+36u,timer_zero);ops.WriteWord(s.hit+72u,0u);
  for(U i:{40u,44u,48u,52u,0u,4u,8u,12u})w(s.hit+i,timer_zero);
  if(!(ops.CallOriginalPoliceRay(ops.ReadWord(ops.ReadWord(owner+8u)+4u),owner+8u,s.filter,s.start,s.end,s.hit)&255u))return true;
  const auto expected=ops.CallOriginalPoliceAttackTarget(ops.ReadWord(ops.ReadWord(owner)+408u),owner);
  return ops.ReadWord(s.hit+56u)==expected;
}
template<class Ops> bool TryBuildOriginalContextPoliceAttack(std::uint32_t method,std::uint32_t frame,OriginalPoliceAttackScratch s,Ops& ops){
  if(method!=0x8217d5d0u&&method!=0x82463ce8u)return false;
  const bool result=CanOriginalPoliceAttack(ops.ReadWord(frame+12u),s,ops);
  ops.WriteByte(ops.ReadWord(frame+4u)+12u,result?1u:0u);return true;
}
// Guarded source scratch composition; missing service rejects before reads.
template<class Ops> bool TryBuildOriginalContextPoliceAttack(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  if(method!=0x8217d5d0u&&method!=0x82463ce8u)return false;
  if constexpr(requires(U a,OriginalPoliceAttackScratch s){
    {ops.AcquireOriginalPoliceAttackScratch()} -> std::same_as<std::optional<OriginalPoliceAttackScratch>>;
    ops.ReleaseOriginalPoliceAttackScratch(s);ops.ReadWord(a);ops.ReadByte(a);ops.WriteWord(a,a);ops.WriteByte(a,a);
    ops.CallOriginalPoliceSocket(a,a,a,a);
    {ops.CallOriginalPoliceRay(a,a,a,a,a,a)} -> std::convertible_to<U>;
    {ops.CallOriginalPoliceAttackTarget(a,a)} -> std::convertible_to<U>;
  }){
    const auto s=ops.AcquireOriginalPoliceAttackScratch();if(!s)return false;
    const auto ok=TryBuildOriginalContextPoliceAttack(method,frame,*s,ops);ops.ReleaseOriginalPoliceAttackScratch(*s);return ok;
  }else return false;
}
} // namespace hulk::eor::source_fields
