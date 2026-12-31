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
// USA 826C9578. association+16 is a list of active cursors, not a table
// node list. Cursor +4 byte selects same-key or unrestricted advance.
// Called before erasing a live primary node; owner association is nonnull.
template<class Ops> void RepairOriginalOwnerCursors(std::uint32_t owner,std::uint32_t node,Ops& ops){
  for(auto c=ops.ReadWord(ops.ReadWord(owner+4u)+16u);c;c=ops.ReadWord(c+12u)){
    if(ops.ReadWord(c)!=node)continue;
    auto next=ops.ReadWord(node+16u);
    if(ops.ReadByte(c+4u)&&next&&ops.ReadWord(next+20u)!=ops.ReadWord(node+20u))next=0u;
    ops.WriteWord(c,next);
  }
}
// USA 826C93F8. Clear secondary before primary, then optionally free the
// original 20-byte association. No observer callback or cursor mutation.
template<class Ops> std::uint32_t DestroyOriginalOwnerAssociation(std::uint32_t association,std::uint32_t flags,Ops& ops){
  ops.ClearRegistryTable(association+8u);ops.ClearRegistryTable(association);
  if(flags&1u)ops.ReleaseRegistryStorage(association,20u,20u);
  return association;
}
// USA 826C95E8. Requires live nonnull association; emptiness is tested
// using the primary head, NOT the secondary root or cursor list.
template<class Ops> void CleanupOriginalOwnerAssociation(std::uint32_t owner,Ops& ops){
  const auto a=ops.ReadWord(owner+4u);
  if(!ops.ReadWord(a)){
    DestroyOriginalOwnerAssociation(a,1u,ops);ops.WriteWord(owner+4u,0u);
  }
}
// Original secondary lookup (826C92D8) with PPC-width storage addresses.
// Table callbacks use the recovered ordered-table ABI, not host pointers.
template<class Ops> bool FindOriginalOwnerEntry(std::uint32_t owner,std::uint32_t mode,std::uint32_t target,std::uint32_t& primary,std::uint32_t& index,Ops& ops){
  const auto a=ops.ReadWord(owner+4u);if(!a)return false;
  auto n=ops.ReadWord(a+12u);
  while(n&&ops.ReadWord(n+20u)!=target)n=ops.ReadWord(n+(target>ops.ReadWord(n+20u)?4u:0u));
  while(n&&ops.ReadWord(n+20u)==target){
    const auto p=ops.ReadWord(n+24u);
    if(ops.ReadWord(p+20u)==mode){primary=p;index=n;return true;}
    n=ops.ReadWord(n+16u);
  }
  return false;
}
// USA 826C99C8 / 826C9B40. Allocation must succeed, as required by the
// original. For modes other than 0/1 target is a live owner object. Both
// primary and secondary allow duplicates; reciprocal mode1 is unique.
template<class Ops> void RegisterOriginalOwner(std::uint32_t owner,std::uint32_t mode,std::uint32_t target,Ops& ops){
  for(;;){
    auto a=ops.ReadWord(owner+4u);
    if(!a){
      a=ops.AllocateRegistryStorage(20u,20u);
      if(a){ops.WriteWord(a,0u);ops.WriteWord(a+4u,0u);ops.WriteWord(a+8u,0u);ops.WriteWord(a+12u,0u);ops.WriteWord(a+16u,0u);}
      ops.WriteWord(owner+4u,a);
    }
    const auto primary=ops.InsertRegistryEntry(a,mode,target,1u);
    ops.InsertRegistryEntry(a+8u,target,primary,1u);
    if(mode==0u||mode==1u)return;
    std::uint32_t p=0u,n=0u;if(FindOriginalOwnerEntry(target,1u,owner,p,n,ops))return;
    const auto previous=owner;owner=target;target=previous;mode=1u;
  }
}
// USA 826C9688 / 826C99C0. Missing pair is a no-op. Reciprocal mode1
// disappears only after the last non-0/1 entry for the target is gone.
// Requires live owners and valid dual indexes, exclusive mutation, and
// original valid lifecycle (no reciprocal self-removal freeing association).
template<class Ops> void UnregisterOriginalOwner(std::uint32_t owner,std::uint32_t mode,std::uint32_t target,Ops& ops){
  std::uint32_t p=0u,n=0u;if(!FindOriginalOwnerEntry(owner,mode,target,p,n,ops))return;
  RepairOriginalOwnerCursors(owner,p,ops);
  const auto a=ops.ReadWord(owner+4u);ops.EraseRegistryEntry(a,p);ops.EraseRegistryEntry(a+8u,n);
  if(mode!=0u&&mode!=1u){
    auto i=ops.ReadWord(a+12u);
    while(i&&ops.ReadWord(i+20u)!=target)i=ops.ReadWord(i+(target>ops.ReadWord(i+20u)?4u:0u));
    bool found=false;
    while(i&&ops.ReadWord(i+20u)==target){
      const auto k=ops.ReadWord(ops.ReadWord(i+24u)+20u);
      if(k!=0u&&k!=1u){found=true;break;}i=ops.ReadWord(i+16u);
    }
    if(!found)UnregisterOriginalOwner(target,1u,owner,ops);
  }
  CleanupOriginalOwnerAssociation(owner,ops);
}
} // namespace hulk::eor::source_fields
