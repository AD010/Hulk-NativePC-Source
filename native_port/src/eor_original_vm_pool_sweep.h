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
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 826E5788. Source-address layout: free head +0, page head +4,
// stride +8, live count +12, backing mode +16. Valid pool ownership
// and acyclic chains are required. Backing free uses original dispatch.
template<class Ops> void TrimOriginalVmPoolStorage(std::uint32_t pool,Ops& ops){
  const auto stride=ops.ReadWord(pool+8u);
  if(!stride)return;
  if(stride>2044u){
    while(const auto p=ops.ReadWord(pool)){
      ops.WriteWord(pool,ops.ReadWord(p));ops.ReleaseVmRawAllocation(p);
    }
    return;
  }
  std::uint32_t highest=0;
  for(auto p=ops.ReadWord(pool+4u);p;p=ops.ReadWord(p)){
    if((p&4095u)&&p>highest)highest=p;
    ops.WriteWord(p+4u,0u);
  }
  const auto cutoff=highest+4096u;
  std::uint32_t low=0,high=0,low_tail=0;
  for(auto p=ops.ReadWord(pool+4u);p;){
    const auto next=ops.ReadWord(p);
    if(p>=cutoff){ops.WriteWord(p,high);high=p;}
    else{ops.WriteWord(p,low);low=p;if(!low_tail)low_tail=p;}
    p=next;
  }
  for(auto p=ops.ReadWord(pool);p;){
    const auto next=ops.ReadWord(p);auto owner=p&~4095u;
    if(p<cutoff){owner=low;while(p<owner||p>=owner+4096u)owner=ops.ReadWord(owner);}
    ops.WriteWord(p,ops.ReadWord(owner+4u));ops.WriteWord(owner+4u,p);p=next;
  }
  if(low_tail){ops.WriteWord(low_tail,high);high=low;}
  ops.WriteWord(pool,0u);ops.WriteWord(pool+4u,0u);
  const auto capacity=4088u/stride;
  for(auto p=high;p;){
    auto block=ops.ReadWord(p+4u);const auto next=ops.ReadWord(p);
    std::uint32_t count=0;for(auto q=block;q;q=ops.ReadWord(q))++count;
    if(count==capacity)ops.ReleaseVmRawAllocation(p);
    else{
      while(block){const auto following=ops.ReadWord(block);ops.WriteWord(block,ops.ReadWord(pool));ops.WriteWord(pool,block);block=following;}
      ops.WriteWord(p,ops.ReadWord(pool+4u));ops.WriteWord(pool+4u,p);
    }
    p=next;
  }
}
// USA 826E59E0 / 826E5A40: destruction is not a lock operation.
template<class Ops> void DestroyOriginalVmPoolStorage(std::uint32_t pool,Ops& ops){
  if(ops.ReadWord(pool+8u)>2044u){TrimOriginalVmPoolStorage(pool,ops);return;}
  auto page=ops.ReadWord(pool+4u);ops.WriteWord(pool,0u);
  while(page){const auto next=ops.ReadWord(page);ops.ReleaseVmRawAllocation(page);page=next;}
  ops.WriteWord(pool+4u,0u);ops.WriteWord(pool+12u,0u);
}
// USA 826B25D8: global metadata pool ownership, not a raw free.
// ResolveVmPoolManager denotes the separately recovered singleton accessor.
template<class Ops> void RecycleOriginalVmPoolRecord(std::uint32_t record,Ops& ops){
  const auto manager=ops.ResolveVmPoolManager();
  if(!record)return;
  ops.WriteWord(record,ops.ReadWord(manager+224u));
  const auto live=ops.ReadWord(manager+236u);
  ops.WriteWord(manager+224u,record);ops.WriteWord(manager+236u,live-1u);
}
// USA 826B2678: trim all 53 chains, retain the cached record even
// if empty, recycle unused records, then trim the metadata pool itself.
template<class Ops> void TrimOriginalVmPoolManager(std::uint32_t manager,Ops& ops){
  for(std::uint32_t i=0;i<53u;++i){
    auto link=manager+i*4u;
    for(auto record=ops.ReadWord(link);record;){
      TrimOriginalVmPoolStorage(record+8u,ops);
      const auto next=ops.ReadWord(record+4u);
      if(!ops.ReadWord(record+20u)&&record!=ops.ReadWord(manager+212u)){
        ops.WriteWord(link,next);DestroyOriginalVmPoolStorage(record+8u,ops);
        RecycleOriginalVmPoolRecord(record,ops);
        ops.WriteWord(manager+220u,ops.ReadWord(manager+220u)-1u);
      }else link=record+4u;
      record=next;
    }
  }
  TrimOriginalVmPoolStorage(manager+224u,ops);
}
// USA 826B2928. The lock wrapper 826D5628 enters the critical section
// and returns 1; low-byte input selects timeout 0 or -1.
template<bool RetainCached = false,class Ops> void SweepOriginalVmSmallPool(std::uint32_t manager,std::uint32_t flag,Ops& ops){
  const auto lock=manager+244u;
  ops.LockVmHeap(lock,(flag&255u)?0u:0xffffffffu);
  if constexpr(!RetainCached){ops.WriteWord(manager+212u,0u);ops.WriteWord(manager+216u,0xffffffffu);}
  TrimOriginalVmPoolManager(manager,ops);
  ops.UnlockVmHeap(lock);
}
} // namespace hulk::eor::source_fields
