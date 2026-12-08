#pragma once
#include "eor_original_police_swap.h"
#include "eor_original_civilian_resource_loader.h"
#include <optional>

namespace hulk::eor::source_fields {
// USA 821220D0/82463858, original wrapper always passes transfer=1.
// Keep resource/world registration on the recovered native paths.
// Live objects, valid nonnull original manager on admitted paths, valid
// resource descriptors, finite matrices, successful mandatory allocations
// and exclusive synchronous source scratch remain caller preconditions.
struct OriginalCivilianSwapScratch {std::uint32_t view,animation;};
template<class Ops> bool TryBuildOriginalContextPoliceSwap(std::uint32_t method,std::uint32_t frame,OriginalCivilianSwapScratch s,Ops& ops){
  if(method!=0x821220d0u&&method!=0x82463858u)return false;
  SwapOriginalPoliceToCivilianWith(ops.ReadWord(frame+12u),1u,ops,
    [&](auto p,auto id){InitializeOriginalCivilianResource(p,id,s.view,s.animation,ops);},
    [&](auto manager,auto p){RegisterOriginalWorldObject(manager,p,ops);});
  return true;
}
// Reject missing original services before game memory access. No
// automatic replacement of a missing manager or failed resource lookup.
template<class Ops> bool TryBuildOriginalContextPoliceSwap(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  if(method!=0x821220d0u&&method!=0x82463858u)return false;
  if constexpr(requires(U a,OriginalCivilianSwapScratch s){
    {ops.AcquireOriginalCivilianSwapScratch()} -> std::same_as<std::optional<OriginalCivilianSwapScratch>>;
    ops.ReleaseOriginalCivilianSwapScratch(s);
    ops.ReadWord(a);ops.ReadByte(a);ops.ReadHalf(a);ops.WriteWord(a,a);ops.WriteByte(a,a);
    {ops.AllocateVmValue(a,a)} -> std::convertible_to<U>;ops.ReleaseVmValue(a,a,a);
    ops.SetOwnerReference(a,a);ops.ResetOwnerReference(a);
    {ops.CallCivilianComponentGate(a)} -> std::convertible_to<U>;
    {ops.ResolveCivilianComponentService(a)} -> std::convertible_to<U>;ops.CallCivilianComponentVirtual(a,a,a);
    {ops.CallCivilianSwapWord(a,a)} -> std::convertible_to<U>;ops.CallCivilianSwapVoid(a,a);ops.CallCivilianSwapBinary(a,a,a);ops.NotifyCivilianObject(a,a);
    ops.PrepareOriginalCivilianObject(a);ops.ReleaseOriginalCivilianResource(a);ops.RetainOriginalCivilianResource(a);
    ops.RemoveOriginalCivilianParentIndex(a,a);{ops.InsertOriginalCivilianParentIndex(a,a,a,a,a)} -> std::convertible_to<U>;
    {ops.LoadOriginalCivilianResource(a,a,a,a)} -> std::convertible_to<U>;ops.BuildOriginalCivilianResourceView(a,a);
    ops.CallOriginalCivilianAnimationCommand(a,a,a);ops.CallOriginalCivilianAnimationWord(a,a,a);
    {ops.TrackOriginalCivilianResource(a,a)} -> std::convertible_to<U>;ops.SelectOriginalCivilianAnimation(a,a);ops.UpdateOriginalCivilianCategory(a,a,a);
    ops.CallOriginalCivilianResourceReady(a,a);{ops.CallOriginalCivilianResourceClock(a,a,a)} -> std::convertible_to<U>;
    ops.InsertOriginalWorldCategory(a,a);ops.InsertOriginalWorldSpatial(a,a);ops.RemoveOriginalWorldPrimary(a,a);
    ops.DetachOriginalWorldParent(a);ops.AttachOriginalWorldChild(a,a);ops.CallOriginalWorldActivate(a,a,a);ops.NotifyOriginalWorldObject(a,a);
  }){
    const auto s=ops.AcquireOriginalCivilianSwapScratch();if(!s)return false;
    const auto handled=TryBuildOriginalContextPoliceSwap(method,frame,*s,ops);ops.ReleaseOriginalCivilianSwapScratch(*s);return handled;
  }else return false;
}
} // namespace hulk::eor::source_fields
