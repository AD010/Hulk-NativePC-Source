#pragma once
// SOURCE-PROVENANCE QUARANTINE (CP377/CP382, 2026-12-31):
// This is a host-side candidate model with synthetic regression coverage only.
// Earlier CP87-92 retail PPC readers fetched instructions as image[VA-ImageBase]
// from a decrypted PE file image. Their source semantics, code hashes, branch
// traces and PPC-vs-C++ differential totals are withdrawn. Do not treat this
// implementation as USA-equivalent or connect it to live NativePC object/VM
// execution until CP382/CP383 section-correct disassembly, call graph, ABI,
// lifetime, observer dispatch and failure behavior are independently validated.
// The C++ tests remain evidence about this host model, not the retail executable.
#include "eor_original_vm_pool_sweep.h"

namespace hulk::eor::source_fields {
// USA 826E5980. Only the mode byte is initialized at +16.
template<class Ops> void InitializeOriginalVmPoolStorage(std::uint32_t pool,Ops& ops){
  for(std::uint32_t i=0;i<16u;i+=4u)ops.WriteWord(pool+i,0u);
  ops.WriteByte(pool+16u,0u);
}
// USA 826E56B0 and 826B23E8. Valid strides [4,INT32_MAX].
// 826B4320 -> 826BAEC0 -> 826BA6A8, alignment 16, metadata zero.
template<class Ops> std::uint32_t AcquireOriginalVmPoolStorage(std::uint32_t pool,Ops& ops){
  if(const auto p=ops.ReadWord(pool)){
    const auto live=ops.ReadWord(pool+12u);
    ops.WriteWord(pool,ops.ReadWord(p));ops.WriteWord(pool+12u,live+1u);return p;
  }
  const auto stride=ops.ReadWord(pool+8u);
  const auto page=ops.AllocateVmRaw(stride>2044u?stride:4096u,16u,0u,0u);
  if(!page)return 0u;
  auto result=page;
  if(stride<=2044u){
    ops.WriteWord(page,ops.ReadWord(pool+4u));ops.WriteWord(pool+4u,page);
    const auto count=4088u/stride;result=page+4096u-count*stride;
    for(std::uint32_t i=1;i<count;++i){const auto p=page+4096u-i*stride;
      ops.WriteWord(p,ops.ReadWord(pool));ops.WriteWord(pool,p);
    }
  }
  ops.WriteWord(pool+12u,ops.ReadWord(pool+12u)+1u);return result;
}
// USA 826B2588. Global singleton may differ from the passed manager.
template<class Ops> std::uint32_t AcquireOriginalVmPoolRecord(Ops& ops){
  return AcquireOriginalVmPoolStorage(ops.ResolveVmPoolManager()+224u,ops);
}
// USA 826B27A0. Valid bucket <53, positive size, initialized singleton.
// The cached record is retained by direct trim; external raw reclaim may
// mutate manager state. Invalid original states are not silently repaired.
template<class Ops> std::uint32_t AcquireOriginalVmPoolBlock(std::uint32_t manager,
    std::uint32_t size,std::uint32_t bucket,Ops& ops){
  const auto lock=manager+244u;ops.LockVmHeap(lock,0xffffffffu);
  if(size!=ops.ReadWord(manager+216u)){
    const auto head=manager+4u*bucket;auto record=ops.ReadWord(head);
    while(record&&ops.ReadWord(record)!=size)record=ops.ReadWord(record+4u);
    if(!record){
      record=AcquireOriginalVmPoolRecord(ops);
      if(!record){ops.UnlockVmHeap(lock);return 0u;}
      InitializeOriginalVmPoolStorage(record+8u,ops);
      ops.WriteByte(record+24u,ops.ReadByte(manager+272u)==1u?1u:0u);
      ops.WriteWord(record,size);ops.WriteWord(record+16u,size<4u?4u:size);
      ops.WriteWord(record+4u,ops.ReadWord(head));ops.WriteWord(head,record);
      ops.WriteWord(manager+220u,ops.ReadWord(manager+220u)+1u);
    }
    ops.WriteWord(manager+212u,record);ops.WriteWord(manager+216u,size);
  }
  auto p=AcquireOriginalVmPoolStorage(ops.ReadWord(manager+212u)+8u,ops);
  if(!p){TrimOriginalVmPoolManager(manager,ops);p=AcquireOriginalVmPoolStorage(ops.ReadWord(manager+212u)+8u,ops);}
  ops.UnlockVmHeap(lock);return p;
}
// USA 826B2348/826B2720. Null does not acquire lock; matching cache
// does not rewrite manager fields. Caller must own a live block.
template<class Ops> void ReleaseOriginalVmPoolBlock(std::uint32_t manager,
    std::uint32_t p,std::uint32_t size,std::uint32_t bucket,Ops& ops){
  if(!p)return;
  const auto lock=manager+244u;ops.LockVmHeap(lock,0xffffffffu);
  auto record=ops.ReadWord(manager+212u);
  if(size!=ops.ReadWord(manager+216u)){
    record=ops.ReadWord(manager+4u*bucket);
    while(record&&ops.ReadWord(record)!=size)record=ops.ReadWord(record+4u);
    ops.WriteWord(manager+212u,record);ops.WriteWord(manager+216u,size);
  }
  ops.WriteWord(p,ops.ReadWord(record+8u));
  ops.WriteWord(record+20u,ops.ReadWord(record+20u)-1u);
  ops.WriteWord(record+8u,p);ops.UnlockVmHeap(lock);
}
} // namespace hulk::eor::source_fields
