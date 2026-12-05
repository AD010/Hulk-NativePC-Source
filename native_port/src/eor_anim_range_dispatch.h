#pragma once
#include "eor_anim_events.h"

namespace hulk::eor::shared_anim {
// USA 826C3910: copy non-owning payload tokens, not list nodes. The
// source is unchanged. Reverse traversal follows +8 to the null link.
// Destination and source are distinct valid original list owners.
template<class Ops> void CopyOriginalAnimationRangeReferences(std::uint32_t destination,
    std::uint32_t source,Ops& ops) {
  auto node=ops.ReadWord(source);
  while(node) {
    const auto next=ops.ReadWord(node+8u);
    InsertOriginalAnimationEvent(destination,ops.ReadWord(node),ops);
    node=next;
  }
}
// USA 825F55D0..825F5608. A full ordinary weight first consumes the
// accumulated ranges with emission disabled. Special bit8 suppresses
// this reset. Copy this track's ranges only if emission is enabled.
// The original later clears local nodes (not payloads) at 825F57F4.
template<class Ops> void DispatchOriginalTrackRanges(std::uint32_t owner,
    std::uint32_t track,std::uint32_t destination,std::uint32_t local,
    std::uint32_t emit,float weight,Ops& ops) {
  if(!(emit&255u))return;
  if(!(ops.ReadWord(track+8u)&0x100u) && weight==1.f)
    ProcessOriginalAnimationEvents(owner,destination,0u,ops);
  CopyOriginalAnimationRangeReferences(destination,local,ops);
}
} // namespace hulk::eor::shared_anim
