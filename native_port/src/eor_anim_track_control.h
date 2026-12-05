#pragma once
#include <bit>
#include <cmath>
#include <cstdint>

namespace hulk::eor::shared_anim {
// USA 825EFE08. All arithmetic operations remain separate binary32
// operations. Reject nonprogressing or nonfinite wraps rather than
// hanging the host on malformed input. The original has no such guard.
inline bool SynchronizeTrackFrame(float previous_frame,std::uint32_t previous_count,
    float offset,std::uint32_t count,float& result) noexcept {
  const float previous_period=static_cast<float>(std::bit_cast<std::int32_t>(previous_count-1u));
  const float period=static_cast<float>(std::bit_cast<std::int32_t>(count-1u));
  float phase=previous_frame/previous_period+offset;
  if(!std::isfinite(phase))return false;
  while(phase>1.f){const float next=phase-1.f;if(!(next<phase))return false;phase=next;}
  while(phase<0.f){const float next=phase+1.f;if(!(next>phase))return false;phase=next;}
  result=phase*period;
  return true;
}
// USA 825F0DB0. Link maintenance; primary lookup and nested table
// operations are explicit backend calls. Missing linked keys violate
// the original dereference precondition; reject them in native code.
template<class Ops> bool ResetTrackLink(std::uint32_t key,std::uint32_t target,
    float offset,Ops& ops) {
  const auto track=ops.FindPrimary(key);
  if(!track)return false;
  const auto old=ops.LinkIndex(track);
  if(old!=0xffffffffu) {
    const auto previous=ops.FindPrimary(old);
    if(!previous)return false;
    ops.EraseNested(previous,key);
  }
  if(target!=0xffffffffu) {
    const auto next=ops.FindPrimary(target);
    if(!next)return false;
    ops.InsertNested(next,key,track,0u);
  }
  ops.SetLinkIndex(track,target);ops.SetLinkOffset(track,offset);
  return true;
}
// USA 825F2A18. The recursive related-track activation, scratch
// construction and phase evaluation are separate operation boundaries.
// Preserve low-byte flag comparison, signed related key, call order,
// and the nested-table condition on deactivation.
template<class Ops> bool SetTrackActivity(std::uintptr_t track,std::uint32_t flags,Ops& ops) {
  const auto flag=static_cast<std::uint8_t>(flags);
  if(ops.ActiveFlag(track)==flag)return true;
  if(flag) {
    if(ops.TrackResource(track))ops.CreateScratch(track);
    ops.InsertActive(ops.TrackKey(track),track,0u);
    const auto link=ops.LinkIndex(track);
    if(std::bit_cast<std::int32_t>(link)>=0) {
      const auto previous=ops.FindPrimary(link);
      if(!previous)return false;
      ops.ActivateRelated(previous,1u);
      ops.SetFrame(track,ops.SynchronizedFrame(track,previous));
    }
  }else if(ops.NestedEmpty(track)) {
    if(ops.TrackResource(track))ops.ClearScratch(track);
    ops.EraseActive(ops.TrackKey(track));
  }
  ops.SetActiveFlag(track,flag);
  return true;
}
// USA 825F5BF0. Destructor type restoration is a logical operation,
// not a write of the original guest vptr into a native C++ object.
// ResetSource, list cleanup, and ordered table cleanup own their fields.
template<class Ops> void DestroyAnimationObject(Ops& ops) {
  ops.RestoreDestructorType();
  ops.ResetSource();
  ops.ClearList(160u);ops.ClearList(64u);
  ops.ClearTable(56u);ops.ClearTable(48u);
  const auto resource=ops.RemainingResource();
  if(resource){ops.ReleaseResource(resource);ops.ClearResourceField();}
}
} // namespace hulk::eor::shared_anim
