#pragma once
#include "eor_anim_pool_lifecycle.h"
#include <cstdint>

namespace hulk::eor::shared_anim {
// USA 825B612C..825B6190: return the OLD reference count, not
// the new count. An absent entry returns zero. When the old count is
// one, erase the entry without first writing zero to its payload.
// Caller must supply the original table erase and lock operations.
template<class Ops> std::uint32_t ReleaseOriginalAuxiliaryReference(
    std::uint32_t manager,std::uint32_t key,Ops& ops) {
  const auto lock=manager+4u,table=manager+40u;
  ops.LockPool(lock,0xffffffffu);
  const auto node=FindOriginalTrackNode(table,key,ops);
  std::uint32_t old=0u;
  if(node) {
    old=ops.ReadWord(node+24u);
    if(old-1u)ops.WriteWord(node+24u,old-1u);
    else ops.EraseAuxiliaryNode(table,node);
  }
  ops.UnlockPool(lock);
  return old;
}
// USA 825B61A4..825B620C: retain an existing key or insert count 1.
// The original reports 1 on the insertion branch regardless of the
// insertion return value. Allocation failure handling is a lower ABI.
template<class Ops> std::uint32_t RetainOriginalAuxiliaryReference(
    std::uint32_t manager,std::uint32_t key,Ops& ops) {
  const auto lock=manager+4u,table=manager+40u;
  ops.LockPool(lock,0xffffffffu);
  const auto node=FindOriginalTrackNode(table,key,ops);
  std::uint32_t count=1u;
  if(node) {
    count=ops.ReadWord(node+24u)+1u;
    ops.WriteWord(node+24u,count);
  } else ops.InsertTrackKey(table,key,1u,0u);
  ops.UnlockPool(lock);
  return count;
}
// USA 826B2598..826B25C8 and 826B25F0..826B2610, after the
// global manager acquisition. Metadata comes from the dedicated pool
// at +224; its release write order differs from the generic size pool.
// Caller owns synchronization, storage and a valid initialized manager.
template<class Ops> std::uint32_t AllocateOriginalPoolMetadata(
    std::uint32_t manager,Ops& ops) {
  return TakeOriginalPoolStorageBlock(manager+224u,ops);
}
template<class Ops> void ReleaseOriginalPoolMetadata(
    std::uint32_t manager,std::uint32_t block,Ops& ops) {
  ReturnOriginalPoolStorageBlock(manager+224u,block,ops);
}
} // namespace hulk::eor::shared_anim
