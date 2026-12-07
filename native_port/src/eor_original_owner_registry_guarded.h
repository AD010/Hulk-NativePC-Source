#pragma once
#include "eor_original_owner_registry.h"
#include <array>

namespace hulk::eor::source_fields {
// Native failure policy, deliberately distinct from the original successful-
// allocation ABI. Live, aligned, distinct owner objects (for reciprocal
// modes), live target/slot and exclusively owned stable address space are
// preconditions. Allocation/release must not reenter or mutate registries.
// Failure preserves registry words and live allocations, not allocator caches.
template<class Registry> bool TryRegisterOriginalOwner(std::uint32_t owner,std::uint32_t mode,std::uint32_t target,Registry& ops){
  using U=std::uint32_t;
  if(!owner||!target||(mode>1u&&owner==target))return false;
  struct Plan{U owner,mode,target,association,primary=0u,secondary=0u;bool fresh;};
  std::array<Plan,2> plans{};
  const auto a=ops.ReadWord(owner+4u);
  plans[0]={owner,mode,target,a,0u,0u,!a};
  unsigned count=1;
  if(mode>1u){
    U p=0u,n=0u;
    if(!FindOriginalOwnerEntry(target,1u,owner,p,n,ops)){
      const auto b=ops.ReadWord(target+4u);
      plans[count++]={target,1u,owner,b,0u,0u,!b};
    }
  }
  // Fixed bound: at most two associations and four ordered nodes.
  struct Block{U address,size;};std::array<Block,6> reserved{};unsigned used=0;
  const auto reserve=[&](U size){const auto p=ops.AllocateRegistryStorage(size,size);if(p)reserved[used++]={p,size};return p;};
  const auto rollback=[&](){while(used){const auto b=reserved[--used];ops.ReleaseRegistryStorage(b.address,b.size,b.size);}};
  for(unsigned i=0;i<count;++i){
    auto& p=plans[i];
    if(p.fresh&&!(p.association=reserve(20u))){rollback();return false;}
    if(!(p.primary=reserve(28u))||!(p.secondary=reserve(28u))){rollback();return false;}
  }
  // No allocation, callbacks, or failure points in the commit phase under
  // the valid-address-space contract. Preserve original successful layout.
  for(unsigned i=0;i<count;++i){
    const auto& p=plans[i];
    if(p.fresh){for(U j=0;j<20u;j+=4u)ops.WriteWord(p.association+j,0u);ops.WriteWord(p.owner+4u,p.association);}
    ops.InsertPreparedRegistryEntry(p.association,p.mode,p.target,p.primary);
    ops.InsertPreparedRegistryEntry(p.association+8u,p.target,p.primary,p.secondary);
  }
  return true;
}
// Guarded counterpart of 826B39B8. Slot must be disjoint from registry
// storage, and its existing nonzero value must identify a live owner with
// exactly one mode0 registration for this slot. New owner is live or zero.
// Reserve before reset, including the association that same-owner reset
// may destroy. Allocator caches and release timing intentionally differ.
template<class Registry> bool TrySetOriginalOwnerReference(std::uint32_t slot,std::uint32_t owner,Registry& ops){
  using U=std::uint32_t;
  if(!slot)return false;
  const U old=ops.ReadWord(slot);
  U prior=0u,index=0u;
  if(old&&!FindOriginalOwnerEntry(old,0u,slot,prior,index,ops))return false;
  if(!owner){ops.ResetOwnerReference(slot);return true;}
  auto a=ops.ReadWord(owner+4u);
  const bool fresh=!a||(owner==old&&ops.ReadWord(a)==prior&&!ops.ReadWord(prior+16u));
  if(fresh){a=ops.AllocateRegistryStorage(20u,20u);if(!a)return false;}
  const auto p=ops.AllocateRegistryStorage(28u,28u);
  if(!p){if(fresh)ops.ReleaseRegistryStorage(a,20u,20u);return false;}
  const auto n=ops.AllocateRegistryStorage(28u,28u);
  if(!n){ops.ReleaseRegistryStorage(p,28u,28u);if(fresh)ops.ReleaseRegistryStorage(a,20u,20u);return false;}
  ops.ResetOwnerReference(slot);
  if(fresh){for(U j=0;j<20u;j+=4u)ops.WriteWord(a+j,0u);ops.WriteWord(owner+4u,a);}
  ops.InsertPreparedRegistryEntry(a,0u,slot,p);
  ops.InsertPreparedRegistryEntry(a+8u,slot,p,n);
  ops.WriteWord(slot,owner);return true;
}
} // namespace hulk::eor::source_fields
