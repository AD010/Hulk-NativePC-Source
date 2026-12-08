#pragma once
#include "eor_original_vm_context_flight_builders.h"
#include "eor_original_pushover_attachment.h"

namespace hulk::eor::source_fields {
// USA 8241DBC8. Enclave permits a null body. Flag precedes body call;
// the component is allocated after effect and sound, not before them.
// The original requires successful 224/12 allocation and live config.
template<class Ops> void EnableOriginalEnclaveFlight(std::uint32_t owner,std::uint32_t result,std::uint32_t temp,std::uint32_t request,Ops& ops){
  const auto body=ops.ReadWord(owner+332u);ops.WriteByte(owner+1510u,1u);
  if(body)ops.CallOriginalFlightState(ops.ReadWord(ops.ReadWord(body)+60u),body,0u);
  const auto handle=owner+1448u;
  if(!HasOriginalFlightHandle(handle,ops)){
    const auto cfg=ResolveOriginalContextTable(owner+1368u,ops);
    CreateOriginalEffectHandle(result,owner,ops.ReadWord(cfg+4u),0x51ba7cb9u,0u,temp,request,ops);
    AssignOriginalEffectHandle(handle,result,ops);DestroyOriginalEffectHandle(result,ops);
  }
  if(ResolveOriginalContextTable(owner+1360u,ops)&&!ops.ReadWord(owner+1444u)){
    const auto cfg=ResolveOriginalContextTable(owner+1360u,ops);
    ops.WriteWord(owner+1444u,StartOriginalFlightSound(owner,ops.ReadWord(cfg+20u),ops));
  }
  if(!ops.ReadWord(owner+1552u)){
    auto p=ops.AllocateVmValue(224u,12u);
    if(p)p=InitializeOriginalPushoverAttachment(p,ops);
    ops.WriteWord(owner+1552u,p);BindOriginalPushoverAttachment(p,owner,ops);
  }
}
// USA 8241BFD0. Sound operation is the original named-property lookup
// 825EEB58 with "time", not the stop-resource call used by other classes.
// The attachment is marked at +196 and detached; it is NOT freed here.
template<class Ops> void DisableOriginalEnclaveFlight(std::uint32_t owner,Ops& ops){
  const auto body=ops.ReadWord(owner+332u);ops.WriteByte(owner+1510u,0u);
  if(body)ops.CallOriginalFlightState(ops.ReadWord(ops.ReadWord(body)+60u),body,1u);
  StopOriginalEffectNative(owner+1448u,ops);
  if(const auto manager=ops.ReadWord(0x82e67fb8u)){
    const auto id=ops.ReadWord(owner+1444u);
    if(const auto n=FindOriginalAttachmentEntry(manager+40u,id,ops)){
      if(const auto sound=ops.ReadWord(n+24u))ops.CallOriginalFlightSoundProperty(sound,0x82038394u);
    }
  }
  const auto p=ops.ReadWord(owner+1552u);ops.WriteWord(owner+1444u,0u);
  if(p){ops.WriteByte(p+196u,1u);ops.WriteWord(owner+1552u,0u);}
}
// USA 8215A800/82430B30.
template<class Ops> bool TryBuildOriginalEnclaveFlight(std::uint32_t method,std::uint32_t frame,std::uint32_t result,std::uint32_t temp,std::uint32_t request,Ops& ops){
  if(method!=0x8215a800u&&method!=0x82430b30u)return false;
  const auto args=ops.ReadWord(frame),owner=ops.ReadWord(frame+12u);
  const bool enabled=ops.ReadByte(ops.ReadWord(args)+12u)!=0u;
  SetOriginalFlightPhysicsState(owner,enabled?0u:1u,ops);
  if(enabled)EnableOriginalEnclaveFlight(owner,result,temp,request,ops);else DisableOriginalEnclaveFlight(owner,ops);
  return true;
}
// Explicit capability gate: missing service or scratch rejects without
// mutation. Same lifetime preconditions as the other Flight handlers.
template<class Scratch,class Ops> bool TryBuildOriginalContextEnclaveFlight(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  if(method!=0x8215a800u&&method!=0x82430b30u)return false;
  if constexpr(requires(U a,Scratch s){
    {ops.AcquireOriginalEffectScratch()} -> std::same_as<std::optional<Scratch>>;
    ops.ReleaseOriginalEffectScratch(s);ops.ReadWord(a);ops.ReadByte(a);ops.WriteWord(a,a);ops.WriteByte(a,a);
    ops.CallOriginalFlightState(a,a,a);ops.SetOwnerReference(a,a);ops.ResetOwnerReference(a);
    {ops.CreateOriginalEffect(a)} -> std::convertible_to<U>;ops.AttachOriginalEffect(a,a);
    {ops.FindOriginalTeleportSound(a,a)} -> std::convertible_to<U>;
    ops.PlayOriginalTeleportSound(a,a,a);ops.CommitOriginalTeleportSound(a);ops.CallOriginalFlightSoundProperty(a,a);
    {ops.AllocateVmValue(a,a)} -> std::convertible_to<U>;ops.ReleaseVmValue(a,a,a);
    ops.SetOriginalLinkedObjectFlags(a,a,a);ops.InsertRegistryEntry(a,a,a,a);
    {ops.CallOriginalAttachmentVirtual(a,a,a)} -> std::convertible_to<U>;
    {ops.CallOriginalAttachmentQuery(a,a)} -> std::convertible_to<U>;ops.CallOriginalAttachmentReady(a,a);
  }){
    const auto scratch=ops.AcquireOriginalEffectScratch();if(!scratch)return false;
    const auto handled=TryBuildOriginalEnclaveFlight(method,frame,scratch->result,scratch->temp,scratch->request,ops);
    ops.ReleaseOriginalEffectScratch(*scratch);return handled;
  }else return false;
}
} // namespace hulk::eor::source_fields
