#pragma once
#include <bit>
#include <cstdint>
#include <concepts>

namespace hulk::eor::source_fields {
// USA 82607AD8. Original binary32 repeated range reduction; inputs must
// be finite and small enough that addition/subtraction makes progress.
// For 8249E910 they are rounded results of the original atan2 CRT call.
template<class Ops> float OriginalPoliceAngleDifference(float first,float second,Ops& ops){
  const auto f=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  const float period=f(0x82002408u);
  while(first>period)first-=period;
  const float zero=f(0x820005a0u);
  while(first<zero)first+=period;
  while(second>period)second-=period;
  while(second<zero)second+=period;
  const float delta=second-first;
  if(delta<f(0x8200244cu))return delta+period;
  if(delta>f(0x82068c74u))return delta-period;
  return delta;
}
// USA 8249E910 (821345F0). CallPoliceAtan2 is the original 82738728
// double CRT boundary, with binary32 operands and explicit rounded result.
// Facing virtual504 receives an independent private 16-byte destination
// (slot 0 or 1) and returns the source address of its vector. The backend
// owns those temporary bytes; the first result remains live through the
// second vtable read. No host pointer cast or assumed axis substitution.
template<class Ops> float OriginalPoliceAngleToDamager(std::uint32_t owner,float x,float z,Ops& ops){
  const auto f=[&](std::uint32_t a){return std::bit_cast<float>(ops.ReadWord(a));};
  const float oz=f(owner+88u),ox=f(owner+80u);
  const float dz=z-oz,dx=x-ox;
  const float target=static_cast<float>(ops.CallPoliceAtan2(dx,dz));
  const auto first_method=ops.ReadWord(ops.ReadWord(owner)+504u);
  const auto first=ops.CallPoliceFacingVector(first_method,owner,0u);
  const auto second_method=ops.ReadWord(ops.ReadWord(owner)+504u);
  const float facing_z=f(first+8u);
  const auto second=ops.CallPoliceFacingVector(second_method,owner,1u);
  const float facing_x=f(second);
  const float facing=static_cast<float>(ops.CallPoliceAtan2(facing_x,facing_z));
  const float delta=OriginalPoliceAngleDifference(facing,target,ops);
  const float low=f(0x8200244cu);
  if(delta<low)return low;
  const float high=f(0x82042df8u);
  return delta>high?high:delta;
}
// USA PoliceSingleAnim::TurnToDamager, 8218CA40 -> 82464318.
// The original reads all three target coordinates, including unused Y.
// Virtual424 receives an original private vector (zero, yaw, zero), here
// passed as three binary32 words. The underlying virtuals and CRT are
// explicit services, not a fabricated turn or an assumed host transform.
template<class Ops> bool TryBuildOriginalContextPoliceTurn(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  if(method!=0x8218ca40u&&method!=0x82464318u)return false;
  if constexpr(requires(U a,float f){
    {ops.CallPoliceAtan2(f,f)} -> std::convertible_to<double>;
    {ops.CallPoliceFacingVector(a,a,a)} -> std::convertible_to<U>;
    ops.CallPoliceTurn(a,a,a,a,a);
  }){
    const auto owner=ops.ReadWord(frame+12u),damager=ops.ReadWord(owner+440u);
    if(!damager)return true;
    const float x=std::bit_cast<float>(ops.ReadWord(damager+80u));
    (void)ops.ReadWord(damager+84u);
    const float z=std::bit_cast<float>(ops.ReadWord(damager+88u));
    const float yaw=OriginalPoliceAngleToDamager(owner,x,z,ops);
    const auto zero=ops.ReadWord(0x820005a0u);
    const auto turn=ops.ReadWord(ops.ReadWord(owner)+424u);
    ops.CallPoliceTurn(turn,owner,zero,std::bit_cast<U>(yaw),zero);
    return true;
  }else return false;
}
} // namespace hulk::eor::source_fields
