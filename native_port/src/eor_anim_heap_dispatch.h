#pragma once
#include <cstdint>

namespace hulk::eor::shared_anim {
// Logical USA heap dispatch; Ops owns valid source storage and lower ABI.
// The global flag is reread at each original decision. No host pointers.
inline constexpr std::uint32_t OriginalHeapLockFlag=0x82ed2ac0u;
// 826B9D5C..826B9DA0: page return, separate lock at heap+72.
template<class Ops> void ReturnOriginalHeapPage(std::uint32_t heap,std::uint32_t page,Ops& ops) {
  if(ops.ReadByte(OriginalHeapLockFlag))ops.LockPool(heap+72u,0xffffffffu);
  ops.WriteWord(page,ops.ReadWord(heap+112u));
  ops.WriteWord(heap+112u,page);
  if(ops.ReadByte(OriginalHeapLockFlag))ops.UnlockPool(heap+72u);
}
// 826BA514..826BA5D4: retain the source lock addresses, including the
// heap+44 unlock on the empty locked route. Do not execute this as a
// native mutex protocol: its lower replenishment contract is unverified.
template<class Ops> std::uint32_t TakeOriginalHeapPage(std::uint32_t heap,Ops& ops) {
  const bool locked=ops.ReadByte(OriginalHeapLockFlag)!=0u;
  if(locked)ops.LockPool(heap+72u,0xffffffffu);
  if(!ops.ReadWord(heap+112u)) {
    if(locked) {
      ops.UnlockPool(heap+72u);
      ops.ReplenishHeapPages(heap);
      if(!ops.ReadWord(heap+112u))ops.ReplenishHeapPagesFallback(heap);
      ops.UnlockPool(heap+44u); // actual call 826D5650, not enter
    } else ops.ReplenishHeapPagesFallback(heap);
  }
  const auto page=ops.ReadWord(heap+112u);
  if(page)ops.WriteWord(heap+112u,ops.ReadWord(page));
  if(locked)ops.UnlockPool(heap+72u);
  return page;
}
// 826B9DB4..826B9E30: null, page range, then general heap dispatch.
// Only the source lower allocator determines validity of general blocks.
template<class Ops> std::uint32_t ReleaseOriginalHeapDispatch(std::uint32_t heap,std::uint32_t block,Ops& ops) {
  if(!block)return 0u;
  if(block>=ops.ReadWord(heap+116u)) {
    ReturnOriginalHeapPage(heap,block,ops);
    return 4096u;
  }
  if(ops.ReadByte(OriginalHeapLockFlag))ops.LockPool(heap+44u,0xffffffffu);
  const auto result=ops.ReleaseGeneralHeap(heap+4u,block);
  if(ops.ReadByte(OriginalHeapLockFlag))ops.UnlockPool(heap+44u);
  return result;
}
// 826BA6B4..826BA760: try page route for exactly 4096 bytes; otherwise
// general heap allocation, one reclamation and at most one retry of
// the entire dispatch (including the page route).
// The sixth argument at method entry is not consumed in this body.
template<class Ops> std::uint32_t AllocateOriginalHeapDispatch(std::uint32_t heap,
    std::uint32_t size,std::uint32_t alignment,std::uint32_t arg6,std::uint32_t arg7,Ops& ops) {
  for(unsigned attempt=0;attempt<2u;++attempt) {
    if(size==4096u)if(const auto page=TakeOriginalHeapPage(heap,ops))return page;
    if(ops.ReadByte(OriginalHeapLockFlag))ops.LockPool(heap+44u,0xffffffffu);
    const auto result=ops.AllocateGeneralHeap(heap+4u,size,alignment,arg6,arg7);
    if(ops.ReadByte(OriginalHeapLockFlag))ops.UnlockPool(heap+44u);
    if(result)return result;
    if(!attempt)ops.ReclaimHeap(heap,1u,1u);
  }
  return 0u;
}
} // namespace hulk::eor::shared_anim
