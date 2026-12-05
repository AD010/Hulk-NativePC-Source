#pragma once
#include "eor_anim_list_cleanup.h"
#include <bit>
#include <cstdint>

namespace hulk::eor::shared_anim {
// 32-bit logical handles; Ops owns their address resolution and allocation.
// USA 826C3828, insert a non-owning event-record pointer after the anchor.
// Existing anchor remains unchanged; only the empty path sets it.
// Allocation failure leaves the list unchanged, as in the original.
template<class Ops> void InsertOriginalAnimationEvent(std::uint32_t owner,
    std::uint32_t payload,Ops& ops) {
  const auto node=ops.AllocateBlock(12u,12u);
  if(!node)return;
  ops.WriteWord(node,payload);ops.WriteWord(node+8u,0u);
  const auto tail=ops.ReadWord(owner);
  if(tail) {
    const auto first=ops.ReadWord(tail+4u);
    ops.WriteWord(tail+4u,node);ops.WriteWord(node+4u,first);
    ops.WriteWord(first+8u,node);
  } else {
    ops.WriteWord(node+4u,node);ops.WriteWord(owner,node);
  }
}
// USA 826C3A30. Payload ownership is intentionally separate.
template<class Ops> void ClearOriginalAnimationEventNodes(std::uint32_t owner,Ops& ops) {
  struct ListView {
    Ops& owner_ops;
    std::uint32_t Next(std::uint32_t token){return owner_ops.ReadWord(token+4u);}
    void ReleaseBlock(std::uint32_t token,std::uint32_t size,std::uint32_t bucket){
      owner_ops.ReleaseBlock(token,size,bucket);
    }
  } view{ops};
  auto anchor=ops.ReadWord(owner);
  ClearOriginalAnimationList(anchor,view);
  ops.WriteWord(owner,anchor);
}
// USA 825F64D8. Destroy all range payloads first, then list nodes.
// Requires the original valid, acyclic-except-anchor ownership topology.
template<class Ops> void DestroyOriginalAnimationRanges(std::uint32_t owner,Ops& ops) {
  const auto tail=ops.ReadWord(owner);
  auto node=tail?ops.ReadWord(tail+4u):0u;
  while(node) {
    const auto next=node==tail?0u:ops.ReadWord(node+4u);
    ops.ReleaseBlock(ops.ReadWord(node),12u,12u);node=next;
  }
  ClearOriginalAnimationEventNodes(owner,ops);
}
// USA 825F2CE8. Event output stores non-owning pointers into resource
// records (80-byte stride, signed frame at +68). Range payloads store
// track,+4 start,+8 end. The backward list walk begins at the anchor.
// Disabled owner flag leaves both lists intact. Disabled low-byte emission
// still updates track+92 and destroys input ranges. Last frame is written
// AFTER all events in a range, not after each matching event.
template<class Ops> void ProcessOriginalAnimationEvents(std::uint32_t owner,
    std::uint32_t ranges,std::uint32_t flags,Ops& ops) {
  if(!ops.ReadByte(owner+144u))return;
  ClearOriginalAnimationEventNodes(owner+64u,ops);
  auto node=ops.ReadWord(ranges);
  while(node) {
    const auto range=ops.ReadWord(node);
    if(flags&255u) {
      const float start=std::bit_cast<float>(ops.ReadWord(range+4u));
      const float end=std::bit_cast<float>(ops.ReadWord(range+8u));
      const float lo=start>end?end:start,hi=start>end?start:end;
      const auto resource=ops.ReadWord(ops.ReadWord(range)+168u);
      const auto count=std::bit_cast<std::int32_t>(ops.ReadWord(resource+180u));
      for(std::int32_t i=0;i<count;++i) {
        const auto tagged=ops.ReadWord(resource+176u);
        const auto table=tagged&1u?tagged&~1u:ops.ReadWord(tagged);
        const auto event=table+80u*static_cast<std::uint32_t>(i);
        const float frame=static_cast<float>(std::bit_cast<std::int32_t>(ops.ReadWord(event+68u)));
        if(frame<lo || frame>hi)continue;
        const auto track=ops.ReadWord(range);
        if(frame!=std::bit_cast<float>(ops.ReadWord(track+92u)))
          InsertOriginalAnimationEvent(owner+64u,event,ops);
      }
    }
    ops.WriteWord(ops.ReadWord(range)+92u,ops.ReadWord(range+8u));
    node=ops.ReadWord(node+8u);
  }
  DestroyOriginalAnimationRanges(ranges,ops);
}
} // namespace hulk::eor::shared_anim
