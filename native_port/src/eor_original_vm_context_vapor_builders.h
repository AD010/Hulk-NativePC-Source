#pragma once
#include "eor_original_effect_handle.h"
#include "eor_original_script_name_hash.h"
#include "eor_original_vm_context_lookup.h"
#include "eor_original_vm_context_vapor_teleport_particle.h"
#include "eor_original_vapor_gas.h"
#include "eor_original_vapor_teleport.h"
#include <concepts>
#include <optional>

namespace hulk::eor::source_fields {
// USA VaporGlobal::StartDizzy, 82169D40/82485598 -> 824834B8.
// Two independent tagged configuration resolutions; original timer and
// count writes precede creation at the DizzyParticleHotPoint hash. The
// persistent handle at owner+1812 is assigned, never reconstructed.
// The source scratch addresses are independent and exclusively live;
// temp+8 must be readable even on a failed/missing effect.
template<class Ops> void StartOriginalVaporDizzy(std::uint32_t owner,std::uint32_t result,
    std::uint32_t temp,std::uint32_t request,Ops& ops){
  const auto first=ResolveOriginalContextTable(owner+1568u,ops);
  ops.WriteWord(owner+1392u,ops.ReadWord(first+128u));
  const auto second=ResolveOriginalContextTable(owner+1568u,ops);
  ops.WriteWord(owner+1396u,ops.ReadWord(second+132u));
  const auto attachment=HashOriginalScriptMessageName(0x8203cbe0u,ops);
  const auto id=ops.ReadWord(owner+1620u);
  CreateOriginalEffectHandle(result,owner,id,attachment,0u,temp,request,ops);
  AssignOriginalEffectHandle(owner+1812u,result,ops);DestroyOriginalEffectHandle(result,ops);
}
// Explicit scratch form: no hidden guest stack or host pointer casts.
// The source address provider must supply distinct 12/12/51-byte
// buffers for every nested invocation.
template<class Ops> bool TryBuildOriginalContextVaporDizzy(std::uint32_t method,std::uint32_t frame,
    std::uint32_t result,std::uint32_t temp,std::uint32_t request,Ops& ops){
  if(method!=0x82169d40u&&method!=0x82485598u)return false;
  StartOriginalVaporDizzy(ops.ReadWord(frame+12u),result,temp,request,ops);return true;
}
// Host composition policy, not original PPC stack allocation. A successful
// reservation owns three live, disjoint source buffers through the entire
// synchronous call. A missing reservation must leave the game untouched.
// Original services must not throw and must balance their owner references.
struct OriginalEffectScratch {std::uint32_t result,temp,request;};
template<class Ops> bool TryBuildOriginalContextVapor(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  if(method==0x8214e240u||method==0x824855e8u)
    return TryBuildOriginalContextVaporTeleport(method,frame,ops);
  if(method==0x8216dcb0u||method==0x824855f0u)
    return TryBuildOriginalContextVaporGasWithScratch<OriginalEffectScratch>(method,frame,ops);
  if(method==0x82115e10u||method==0x824855f8u)
    return TryBuildOriginalContextVaporParticleWithScratch<OriginalEffectScratch>(method,frame,ops);
  if(method!=0x82169d40u&&method!=0x82485598u)return false;
  if constexpr(requires(U a,OriginalEffectScratch s){
    {ops.AcquireOriginalEffectScratch()} -> std::same_as<std::optional<OriginalEffectScratch>>;
    ops.ReleaseOriginalEffectScratch(s);ops.SetOwnerReference(a,a);ops.ResetOwnerReference(a);
    {ops.CreateOriginalEffect(a)} -> std::convertible_to<U>;ops.AttachOriginalEffect(a,a);
    ops.ReadByte(a);ops.WriteWord(a,a);ops.WriteByte(a,a);
  }){
    const auto scratch=ops.AcquireOriginalEffectScratch();if(!scratch)return false;
    const bool handled=TryBuildOriginalContextVaporDizzy(method,frame,scratch->result,scratch->temp,scratch->request,ops);
    ops.ReleaseOriginalEffectScratch(*scratch);return handled;
  }else return false;
}
} // namespace hulk::eor::source_fields
