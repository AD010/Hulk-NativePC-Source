#pragma once
#include <cstdint>
#include <stdexcept>

namespace hulk::eor::shared_anim {
// USA 826B27AC..826B28C8/826B2920. Source-address witness, not a host
// allocator. Metadata allocation, slab growth, reclamation and locks
// are explicit backend boundaries; no live PPC replacement yet.
// Valid positive signed size, original bucket and noncorrupt lists.
template<class Ops> std::uint32_t AllocateOriginalPoolBlock(std::uint32_t manager,
    std::uint32_t size,std::uint32_t bucket,Ops& ops) {
  if(!size || size>0x7fffffffu || bucket>=53u)
    throw std::invalid_argument("original pool allocation domain");
  const auto lock=manager+244u;
  ops.LockPool(lock,0xffffffffu);
  const auto finish=[&](std::uint32_t block){ops.UnlockPool(lock);return block;};
  if(ops.ReadWord(manager+216u)!=size) {
    const auto slot=manager+4u*bucket;
    auto pool=ops.ReadWord(slot);
    while(pool && ops.ReadWord(pool)!=size)pool=ops.ReadWord(pool+4u);
    if(!pool) {
      pool=ops.AllocatePoolMetadata(28u);
      if(pool)ops.InitializePoolStorage(pool+8u);
      if(!pool)return finish(0u);
      ops.WriteByte(pool+24u,ops.ReadByte(manager+272u)==1u?1u:0u);
      ops.WriteWord(pool,size);
      ops.WriteWord(pool+16u,size>=4u?size:4u);
      ops.WriteWord(pool+4u,ops.ReadWord(slot));
      ops.WriteWord(slot,pool);
      ops.WriteWord(manager+220u,ops.ReadWord(manager+220u)+1u);
    }
    ops.WriteWord(manager+212u,pool);
    ops.WriteWord(manager+216u,size);
  }
  const auto take=[&](std::uint32_t storage){
    const auto block=ops.ReadWord(storage);
    if(!block)return ops.GrowPoolStorage(storage);
    const auto count=ops.ReadWord(storage+12u);
    const auto next=ops.ReadWord(block);
    ops.WriteWord(storage,next);
    ops.WriteWord(storage+12u,count+1u);
    return block;
  };
  auto block=take(ops.ReadWord(manager+212u)+8u);
  if(!block) {
    ops.TrimUnusedPools(manager);
    block=take(ops.ReadWord(manager+212u)+8u);
  }
  return finish(block);
}
// USA 826B16E8..826B16F8 with actual nested 826B0B14..826B0B6C.
// The table anchor points at the first node; its +12 is the tail.
// Release nodes backwards, never destroy the borrowed track payload.
template<class Ops> void DestroyOriginalTrackLinkTable(std::uint32_t table,Ops& ops) {
  const auto anchor=ops.ReadWord(table);
  auto node=anchor?ops.ReadWord(anchor+12u):0u;
  while(node) {
    const auto next=node==ops.ReadWord(table)?0u:ops.ReadWord(node+12u);
    ops.ReleaseBlock(node,28u,28u);
    node=next;
  }
  ops.WriteWord(table,0u);
  ops.WriteWord(table+4u,0u);
}
// USA 825B62EC..825B636C. The source first releases an auxiliary
// keyed reference; nonzero return suppresses the resource release.
// Virtual callback precedes lock acquisition and may mutate refcount.
template<class Ops> void ReleaseOriginalManagedAnimationResource(std::uint32_t manager,
    std::uint32_t resource,Ops& ops) {
  if(ops.ReleaseAuxiliaryReference(manager,ops.ReadWord(resource+12u)))return;
  ops.CallResourceVirtual(ops.ReadWord(ops.ReadWord(resource)+64u),resource);
  const auto lock=manager+4u;
  ops.LockPool(lock,0xffffffffu);
  const auto count=ops.ReadWord(resource+16u)-1u;
  ops.WriteWord(resource+16u,count);
  if(!count)ops.EraseResourceKey(manager+32u,ops.ReadWord(resource+12u));
  ops.UnlockPool(lock);
  if(!count)ops.CallResourceVirtual(ops.ReadWord(ops.ReadWord(resource)+60u),resource);
}
} // namespace hulk::eor::shared_anim
