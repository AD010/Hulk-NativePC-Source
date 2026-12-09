#pragma once
#include "eor_original_vm_page_range.h"
#include "eor_original_vm_arena_search.h"
#include "eor_original_vm_value_mutation.h"

namespace hulk::eor::source_fields {
inline constexpr std::uint32_t kOriginalVmDescriptorCount=64000u;
inline constexpr std::uint32_t kOriginalVmDescriptorBytes=12u*kOriginalVmDescriptorCount;
inline constexpr std::uint32_t kOriginalVmDescriptorRegionBytes=16u*kOriginalVmDescriptorCount;
// USA 826E85A0: prepend contiguous slots in descending address order.
// The existing head is preserved at the end. Valid nonwrapping storage,
// positive stride and count <= INT32_MAX are caller preconditions.
template<class Ops> void PrependOriginalVmDescriptorSlots(std::uint32_t head,
    std::uint32_t stride,std::uint32_t count,std::uint32_t base,Ops& ops){
  if(!base)return;
  while(count){const auto p=base+(--count)*stride;
    ops.WriteWord(p,ops.ReadWord(head));ops.WriteWord(head,p);
  }
}
// USA 826BA3C4..826BA4FC. The descriptor table is caller-owned memory,
// NOT a collection of allocations from the size-12 small pool. The
// preceding manager construction must have initialized the free head.
// The buffer must fit the aligned metadata region and initial page range.
// Original ignores the initial-page result; not a safe host constructor.
template<class Ops> void InitializeOriginalVmHeapRegion(std::uint32_t manager,
    std::uint32_t base,std::uint32_t size,std::uint32_t pages,Ops& ops){
  if(ops.ReadByte(0x82ed2ac0u))ops.LockVmHeap(manager+44u,0xffffffffu);
  if(ops.ReadByte(0x82ed2ac0u))ops.LockVmHeap(manager+72u,0xffffffffu);
  const auto table=(base+3u)&~3u;
  ops.WriteWord(manager+184u,table);ops.WriteByte(manager,0u);
  ops.WriteWord(manager+188u,table+kOriginalVmDescriptorBytes);
  ops.ZeroVmHeapBytes(table,kOriginalVmDescriptorBytes);
  ops.WriteWord(manager+192u,0u);ops.WriteWord(manager+228u,0u);
  PrependOriginalVmDescriptorSlots(manager+196u,12u,kOriginalVmDescriptorCount,table,ops);
  const auto start=table+kOriginalVmDescriptorRegionBytes;
  InitializeOriginalVmArena(manager+4u,start,base-start+size,ops);
  const auto end=OriginalVmFreeTailEnd(manager+4u,ops);
  const auto reserve=end&4095u;
  ops.WriteWord(manager+124u,0u);ops.WriteWord(manager+128u,0u);
  ops.WriteWord(manager+116u,0u);ops.WriteWord(manager+104u,0u);
  ops.WriteWord(manager+112u,0u);ops.WriteWord(manager+120u,end);
  ops.WriteWord(manager+108u,reserve);ops.WriteWord(manager+100u,reserve);
  (void)InitializeOriginalVmHeapPageRange(manager,pages,ops);
  for(std::uint32_t i=0;i<12u;++i)ops.WriteWord(manager+136u+4u*i,0u);
  if(ops.ReadByte(0x82ed2ac0u))ops.UnlockVmHeap(manager+72u);
  if(ops.ReadByte(0x82ed2ac0u))ops.UnlockVmHeap(manager+44u);
}
// Deliberate non-matching policy for serialized callers with a valid
// initialized table and stable lock flag. No descriptor => no arena carve.
// A failed carve returns its reserved descriptor ONLY to its own table.
// The original 826BA798 path remains available for differential tests.
// Valid source-address arena/lock/raw operations are still required.
template<class Ops> std::uint32_t AllocateGuardedVmHeapToken(std::uint32_t manager,
    std::uint32_t first,std::uint32_t second,std::uint32_t size,
    std::uint32_t alignment,std::uint32_t metadata,std::uint32_t extra,
    std::uint32_t scratch,Ops& ops){
  if(size>0x7ffffff0u||alignment<4u||alignment>32768u||(alignment&(alignment-1u)))return 0u;
  if(!ops.ReadByte(manager)||size==4096u){
    const auto raw=ops.AllocateVmRaw(size,alignment,metadata,extra);
    if(raw)return raw|1u;
    MeasureOriginalVmArena(manager+4u,scratch,scratch+4u,ops);return 0u;
  }
  const bool locked=ops.ReadByte(0x82ed2ac0u)!=0u;
  if(locked)ops.LockVmHeap(manager+44u,0xffffffffu);
  const auto descriptor=ops.ReadWord(manager+196u);
  ops.WriteWord(scratch,descriptor);
  if(!descriptor){if(locked)ops.UnlockVmHeap(manager+44u);return 0u;}
  ops.WriteWord(manager+196u,ops.ReadWord(descriptor));
  const auto block=SearchOriginalVmArena(manager+4u,size,alignment,metadata,extra,false,ops);
  if(block){
    ops.WriteWord(manager+228u,ops.ReadWord(manager+228u)+1u);
    ops.WriteWord(descriptor,block);ops.WriteHalf(descriptor+10u,first&65535u);
    ops.WriteWord(descriptor+4u,second);ops.WriteHalf(descriptor+8u,alignment);
    const auto old=ops.ReadWord(manager+192u);
    ops.WriteWord(manager+192u,descriptor>old?descriptor:old);
  }else{
    ops.WriteWord(descriptor,ops.ReadWord(manager+196u));ops.WriteWord(manager+196u,descriptor);
    MeasureOriginalVmArena(manager+4u,scratch+4u,scratch,ops);
  }
  if(locked)ops.UnlockVmHeap(manager+44u);
  return block?descriptor:0u;
}
} // namespace hulk::eor::source_fields
