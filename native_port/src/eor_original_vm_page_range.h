#pragma once
#include "eor_anim_heap_dispatch.h"
#include "eor_original_vm_arena_resize.h"

namespace hulk::eor::source_fields {
// USA 826CEB50: choose the last free node whose successor starts
// below the requested payload. Original requires a nonempty free list.
// Valid addresses, nonwrapping ranges and a four-byte aligned payload.
template<class Ops> std::uint32_t AllocateOriginalVmArenaAt(std::uint32_t arena,
    std::uint32_t address,std::uint32_t size,std::uint32_t metadata,Ops& ops) {
  auto rounded=(size+3u)&~3u;if(rounded<8u)rounded=8u;
  auto node=ops.ReadWord(arena);
  for(auto next=ops.ReadWord(node+12u);next&&next<address;next=ops.ReadWord(node+12u))node=next;
  if(node>address-8u||node+(ops.ReadWord(node+4u)&0x7fffffffu)<address+rounded)return 0u;
  return CarveOriginalVmArenaBlock(arena,address,size,node,metadata,ops);
}
// USA 826B99CC..826B9AB8. 826CE678 is a literal return-zero leaf,
// both calls have no observable state effects. On allocation failure
// try to restore the previous range; its return is ignored by original.
// Requires a valid page range and free-list storage; not transactional.
template<class Ops> bool InitializeOriginalVmHeapPageRange(std::uint32_t heap,
    std::uint32_t count,Ops& ops) {
  if(count==ops.ReadWord(heap+104u))return true;
  const auto arena=heap+4u;
  ReleaseOriginalVmArenaBlock(arena,ops.ReadWord(heap+116u),ops);
  const auto bytes=(count<<12)+ops.ReadWord(heap+108u);
  const auto page=AllocateOriginalVmArenaAt(arena,ops.ReadWord(heap+120u)-bytes,bytes,0x82072838u,ops);
  if(!page){
    const auto old_bytes=(ops.ReadWord(heap+104u)<<12)+ops.ReadWord(heap+108u);
    (void)AllocateOriginalVmArenaAt(arena,ops.ReadWord(heap+120u)-old_bytes,old_bytes,0x82072838u,ops);
    return false;
  }
  const auto old_count=ops.ReadWord(heap+104u);
  for(std::uint32_t i=old_count,p=page;i<count;++i,p+=4096u){
    ops.WriteWord(p,ops.ReadWord(heap+112u));ops.WriteWord(heap+112u,p);
  }
  ops.WriteWord(heap+104u,count);ops.WriteWord(heap+116u,page);ops.WriteWord(heap+100u,bytes);
  return true;
}
// USA 826B9E64..826B9F8C: first sweep small-block pool, then remove
// only contiguous free pages starting at the current low boundary.
// The original leaves +100 unchanged in this path. Pool sweep is an
// explicit boundary (826B2500 -> 826B2928), not a fabricated allocator.
template<class Ops> void ReclaimOriginalVmHeapPages(std::uint32_t heap,
    std::uint32_t pages,std::uint32_t pool,Ops& ops) {
  ops.SweepVmSmallPool(heap,pool);
  if(!(pages&255u))return;
  shared_anim::AcquireOriginalHeapLockPair(heap,ops);
  std::uint32_t removed=0;
  while(removed<ops.ReadWord(heap+104u)){
    const auto wanted=ops.ReadWord(heap+116u)+(removed<<12);
    auto node=ops.ReadWord(heap+112u);std::uint32_t previous=0;
    while(node&&node!=wanted){previous=node;node=ops.ReadWord(node);}
    if(!node)break;
    const auto next=ops.ReadWord(node);
    ops.WriteWord(previous?previous:heap+112u,next);
    ++removed;
  }
  if(removed){
    const auto count=ops.ReadWord(heap+104u)-removed;
    const auto arena=heap+4u;
    ReleaseOriginalVmArenaBlock(arena,ops.ReadWord(heap+116u),ops);
    const auto bytes=(count<<12)+ops.ReadWord(heap+108u);
    const auto page=AllocateOriginalVmArenaAt(arena,ops.ReadWord(heap+120u)-bytes,bytes,0x82072838u,ops);
    ops.WriteWord(heap+104u,count);ops.WriteWord(heap+116u,page);
  }
  if(ops.ReadByte(0x82ed2ac0u)){ops.UnlockPool(heap+72u);ops.UnlockPool(heap+44u);}
}
} // namespace hulk::eor::source_fields
