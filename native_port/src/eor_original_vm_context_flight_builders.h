#pragma once
#include "eor_original_flight_state.h"
#include "eor_original_effect_handle.h"
#include "eor_original_effect_scheduler.h"
#include "eor_original_vm_context_lookup.h"
#include <concepts>
#include <optional>

namespace hulk::eor::source_fields {
// USA 822B4110/823083B8, same audio admission as Vapor but retain r3.
template<class Ops> std::uint32_t StartOriginalFlightSound(std::uint32_t owner,std::uint32_t id,Ops& ops){
  if(!ops.ReadWord(0x82e67fb8u)||!id)return 0u;
  const auto sound=ops.FindOriginalTeleportSound(id,0u);if(!sound)return 0u;
  ops.PlayOriginalTeleportSound(sound,owner,0xffffffffu);ops.CommitOriginalTeleportSound(sound);
  return ops.ReadWord(sound);
}
// USA 822B4140/82307EB0/825D7ED0/826B0918 (null output argument).
// The final 82307E10 sound stop is a separate synchronous service.
template<class Ops> void StopOriginalFlightSound(std::uint32_t id,Ops& ops){
  if(!ops.ReadWord(0x82e67fb8u))return;
  const auto manager=ops.ReadWord(0x82e67fb8u);
  for(auto n=ops.ReadWord(manager+44u);n;){
    const auto key=ops.ReadWord(n+20u);
    if(id==key){if(const auto sound=ops.ReadWord(n+24u))ops.StopOriginalFlightSoundResource(sound);return;}
    n=ops.ReadWord(n+(id>key?4u:0u));
  }
}
// USA 82424138. Body pointer is mandatory on this class, unlike Enclave.
// The tracked attachment service must preserve the original handle lifetime
// contract; it is NOT automatically replaced by the recovered scheduler.
template<class Ops> void EnableOriginalEnclaveLeaderFlight(std::uint32_t owner,std::uint32_t result,std::uint32_t temp,std::uint32_t request,Ops& ops){
  const auto sound=ops.ReadWord(owner+1552u);ops.WriteByte(owner+1581u,1u);
  if(!sound){const auto config=ResolveOriginalContextTable(owner+1424u,ops);ops.WriteWord(owner+1552u,StartOriginalFlightSound(owner,ops.ReadWord(config+4u),ops));}
  const auto handle=owner+1556u;
  if(!HasOriginalFlightHandle(handle,ops)&&ResolveOriginalContextTable(owner+1432u,ops)){
    const auto config=ResolveOriginalContextTable(owner+1432u,ops);
    CreateOriginalEffectHandle(result,owner,ops.ReadWord(config+4u),0x6f1e6b16u,0u,temp,request,ops);
    AssignOriginalEffectHandle(handle,result,ops);DestroyOriginalEffectHandle(result,ops);
  }
  const auto body=ops.ReadWord(owner+332u);ops.CallOriginalFlightState(ops.ReadWord(ops.ReadWord(body)+60u),body,0u);
}
// USA 82423258. Stop the effect first, then clear the flag and sound.
template<class Ops> void DisableOriginalEnclaveLeaderFlight(std::uint32_t owner,Ops& ops){
  StopOriginalEffectNative(owner+1556u,ops);
  const auto sound=ops.ReadWord(owner+1552u);ops.WriteByte(owner+1581u,0u);
  StopOriginalFlightSound(sound,ops);
  const auto body=ops.ReadWord(owner+332u);ops.WriteWord(owner+1552u,0u);
  ops.CallOriginalFlightState(ops.ReadWord(ops.ReadWord(body)+60u),body,1u);
}
// USA 82173C00/8242B3E0. VM Boolean byte is inverted for physics.
// Source frame, scratch and game object lifetimes must be valid.
template<class Ops> bool TryBuildOriginalEnclaveLeaderFlight(std::uint32_t method,std::uint32_t frame,std::uint32_t result,std::uint32_t temp,std::uint32_t request,Ops& ops){
  if(method!=0x82173c00u&&method!=0x8242b3e0u)return false;
  const auto args=ops.ReadWord(frame),owner=ops.ReadWord(frame+12u);
  const bool enabled=ops.ReadByte(ops.ReadWord(args)+12u)!=0u;
  SetOriginalFlightPhysicsState(owner,enabled?0u:1u,ops);
  if(enabled)EnableOriginalEnclaveLeaderFlight(owner,result,temp,request,ops);else DisableOriginalEnclaveLeaderFlight(owner,ops);
  return true;
}
// USA 824494F0. Three independent handles, each resolves the original
// configuration again; preserve captured resource ID across all three.
// The three synchronous creations reuse the original private stack slots.
template<class Ops> void EnableOriginalHulkBusterFlight(std::uint32_t owner,std::uint32_t result,std::uint32_t temp,std::uint32_t request,Ops& ops){
  const auto id=ops.ReadWord(owner+1472u);ops.WriteByte(owner+1464u,1u);
  for(std::uint32_t i=0;i<3u;++i){
    const auto handle=owner+1476u+12u*i;
    if(HasOriginalFlightHandle(handle,ops))continue;
    const auto config=ResolveOriginalContextTable(owner+1424u,ops);
    CreateOriginalEffectHandle(result,owner,id,ops.ReadWord(config+84u+4u*i),0u,temp,request,ops);
    AssignOriginalEffectHandle(handle,result,ops);DestroyOriginalEffectHandle(result,ops);
  }
  if(const auto sound=ops.ReadWord(owner+1512u);sound&&!ops.ReadWord(owner+1516u))
    ops.WriteWord(owner+1516u,StartOriginalFlightSound(owner,sound,ops));
  const auto body=ops.ReadWord(owner+332u);ops.CallOriginalFlightState(ops.ReadWord(ops.ReadWord(body)+60u),body,0u);
}
// USA 82447CD0. Unlike EnclaveLeader, clear flag before stopping effects.
template<class Ops> void DisableOriginalHulkBusterFlight(std::uint32_t owner,Ops& ops){
  ops.WriteByte(owner+1464u,0u);
  for(std::uint32_t i=0;i<3u;++i)StopOriginalEffectNative(owner+1476u+12u*i,ops);
  StopOriginalFlightSound(ops.ReadWord(owner+1516u),ops);
  const auto body=ops.ReadWord(owner+332u);ops.WriteWord(owner+1516u,0u);
  ops.CallOriginalFlightState(ops.ReadWord(ops.ReadWord(body)+60u),body,1u);
}
// USA 8214F8F0/8244B948. Physics and the movement scalar always change;
// nonzero config+96 suppresses both class-specific transitions.
// Finite binary32 scalar, original live config and body preconditions.
template<class Ops> bool TryBuildOriginalHulkBusterFlight(std::uint32_t method,std::uint32_t frame,std::uint32_t result,std::uint32_t temp,std::uint32_t request,Ops& ops){
  if(method!=0x8214f8f0u&&method!=0x8244b948u)return false;
  const auto args=ops.ReadWord(frame),owner=ops.ReadWord(frame+12u);
  const bool enabled=ops.ReadByte(ops.ReadWord(args)+12u)!=0u;
  SetOriginalFlightPhysicsState(owner,enabled?0u:1u,ops);
  ops.WriteWord(owner+984u,ops.ReadWord(owner+(enabled?1568u:1572u)));
  if(!ops.ReadWord(ResolveOriginalContextTable(owner+1424u,ops)+96u)){
    if(enabled)EnableOriginalHulkBusterFlight(owner,result,temp,request,ops);else DisableOriginalHulkBusterFlight(owner,ops);
  }
  return true;
}
// Host composition gate. Missing services or scratch must reject before
// mutation. Scratch is retained for the synchronous call only; the caller
// must meet the separate tracked attachment lifetime contract.
template<class Scratch,class Ops> bool TryBuildOriginalContextFlight(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  const bool leader=method==0x82173c00u||method==0x8242b3e0u;
  if(!leader&&method!=0x8214f8f0u&&method!=0x8244b948u)return false;
  if constexpr(requires(U a,Scratch s){
    {ops.AcquireOriginalEffectScratch()} -> std::same_as<std::optional<Scratch>>;
    ops.ReleaseOriginalEffectScratch(s);ops.ReadWord(a);ops.ReadByte(a);ops.WriteWord(a,a);ops.WriteByte(a,a);
    ops.CallOriginalFlightState(a,a,a);ops.SetOwnerReference(a,a);ops.ResetOwnerReference(a);
    {ops.CreateOriginalEffect(a)} -> std::convertible_to<U>;ops.AttachOriginalEffect(a,a);
    {ops.FindOriginalTeleportSound(a,a)} -> std::convertible_to<U>;
    ops.PlayOriginalTeleportSound(a,a,a);ops.CommitOriginalTeleportSound(a);ops.StopOriginalFlightSoundResource(a);
    {ops.AllocateVmValue(a,a)} -> std::convertible_to<U>;ops.ReleaseVmValue(a,a,a);
  }){
    const auto scratch=ops.AcquireOriginalEffectScratch();if(!scratch)return false;
    const auto handled=leader?TryBuildOriginalEnclaveLeaderFlight(method,frame,scratch->result,scratch->temp,scratch->request,ops):
      TryBuildOriginalHulkBusterFlight(method,frame,scratch->result,scratch->temp,scratch->request,ops);
    ops.ReleaseOriginalEffectScratch(*scratch);return handled;
  }else return false;
}
} // namespace hulk::eor::source_fields
