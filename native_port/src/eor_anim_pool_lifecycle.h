#pragma once
#include "eor_anim_pool_storage.h"
#include "eor_anim_pool_trim.h"

namespace hulk::eor::shared_anim {
// USA 826B23E8: take an existing block or grow the original storage.
// Caller owns storage synchronization and the backing allocation boundary.
template<class Ops> std::uint32_t TakeOriginalPoolStorageBlock(std::uint32_t storage,Ops& ops) {
  const auto block=ops.ReadWord(storage);
  if(!block)return GrowOriginalPoolStorage(storage,ops);
  const auto count=ops.ReadWord(storage+12u);
  const auto next=ops.ReadWord(block);
  ops.WriteWord(storage,next);
  ops.WriteWord(storage+12u,count+1u);
  return block;
}
// USA 826B2418: storage-level release, not generic size-class release.
// The latter writes the count before the head; this body does the reverse.
template<class Ops> void ReturnOriginalPoolStorageBlock(std::uint32_t storage,
    std::uint32_t block,Ops& ops) {
  if(!block)return;
  ops.WriteWord(block,ops.ReadWord(storage));
  const auto count=ops.ReadWord(storage+12u);
  ops.WriteWord(storage,block);
  ops.WriteWord(storage+12u,count-1u);
}
// USA 826B22C8..826B22E8, called by shutdown thunk 82CC0710.
// 826D5620 is an empty leaf in this image. Keep it as an explicit
// boundary; do not infer that a native mutex requires no destruction.
// Only metadata storage is destroyed here. Do not invent a bucket walk,
// clear the published pointer, or reset the initialization guard.
template<class Ops> void DestroyOriginalPoolManager(std::uint32_t manager,Ops& ops) {
  ops.WriteWord(0x82ed2844u,0u);
  ops.DestroyPoolLock(manager+244u);
  DestroyOriginalPoolStorage(manager+224u,ops);
}
template<class Ops> void ShutdownOriginalPoolManager(Ops& ops) {
  DestroyOriginalPoolManager(0x82ed2848u,ops);
}
} // namespace hulk::eor::shared_anim
