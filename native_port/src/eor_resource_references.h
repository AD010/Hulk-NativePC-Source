#pragma once
#include <cstdint>

namespace hulk::eor::resource {
// Original manager pending-key table, USA 825B6120. Return the previous
// count, not the decremented value. The node is erased on transition to
// zero; no explicit reference write occurs on that branch. Lock/lookup/
// erase are backend boundaries, not a replacement for the game's heap.
template<class Ops> std::uint32_t ReleasePendingKey(std::uint32_t manager,
    std::uint32_t key,Ops& ops) {
  const auto lock=manager+4u,table=manager+40u;
  ops.Lock(lock,0xffffffffu);
  const auto node=ops.FindNode(table,key,0u);
  std::uint32_t old=0;
  if(node) {
    old=ops.ReadWord(node+24u);
    const auto next=old-1u;
    if(next)ops.WriteWord(node+24u,next);
    else ops.EraseNode(table,node);
  }
  ops.Unlock(lock);
  return old;
}
// USA 825B5940 / 825CC048. Manager-owned references are serialized;
// detached resources update their own counter with original modulo32.
template<class Ops> void RetainOriginalResource(std::uint32_t resource,Ops& ops) {
  const auto owner=ops.ReadWord(resource+8u);
  if(owner)ops.Lock(owner+4u,0xffffffffu);
  ops.WriteWord(resource+16u,ops.ReadWord(resource+16u)+1u);
  if(owner)ops.Unlock(owner+4u);
}
// USA 825B62E0 and 825CBFD0. Resource+8 manager, +12 key, +16 count.
// Virtual +64 is called before reference decrement, virtual +60 after
// the zero transition. For manager resources, erase key under the lock
// and release the lock BEFORE the final virtual call. Preserve callback
// order and re-read the fields they may modify. Valid non-null resource
// and original manager ownership topology are required.
template<class Ops> void ReleaseOriginalResource(std::uint32_t resource,Ops& ops) {
  const auto owner=ops.ReadWord(resource+8u);
  if(owner && ReleasePendingKey(owner,ops.ReadWord(resource+12u),ops))return;
  ops.CallVirtual(resource,64u);
  if(owner)ops.Lock(owner+4u,0xffffffffu);
  const auto next=ops.ReadWord(resource+16u)-1u;
  ops.WriteWord(resource+16u,next);
  if(!next && owner)ops.EraseKey(owner+32u,ops.ReadWord(resource+12u));
  if(owner)ops.Unlock(owner+4u);
  if(!next)ops.CallVirtual(resource,60u);
}
} // namespace hulk::eor::resource
