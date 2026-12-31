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
#include "eor_original_owner_registry_lifecycle.h"

namespace hulk::eor::source_fields {
// Cursor scratch is a disjoint live 16-byte frame, unique per nested traversal.
// The list is forward-null-terminated, with the head's previous pointing at tail.
template<class Ops> void LinkOriginalOwnerCursor(std::uint32_t association,std::uint32_t cursor,bool same_key,Ops& ops){
  ops.WriteByte(cursor+4u,same_key?1u:0u);ops.WriteWord(cursor+12u,0u);
  const auto head=ops.ReadWord(association+16u);
  if(head){const auto tail=ops.ReadWord(head+8u);ops.WriteWord(head+8u,cursor);ops.WriteWord(cursor+8u,tail);ops.WriteWord(tail+12u,cursor);}
  else{ops.WriteWord(cursor+8u,cursor);ops.WriteWord(association+16u,cursor);}
}
template<class Ops> void UnlinkOriginalOwnerCursor(std::uint32_t owner,std::uint32_t cursor,Ops& ops){
  const auto a=ops.ReadWord(owner+4u);if(!a)return;
  const auto next=ops.ReadWord(cursor+12u),prev=ops.ReadWord(cursor+8u);
  if(next)ops.WriteWord(next+8u,prev);else ops.WriteWord(ops.ReadWord(a+16u)+8u,prev);
  if(ops.ReadWord(a+16u)==cursor)ops.WriteWord(a+16u,next);else ops.WriteWord(prev+12u,next);
}
template<class Ops> std::uint32_t OriginalOwnerExactKey(std::uint32_t table,std::uint32_t key,Ops& ops){
  auto n=ops.ReadWord(table+4u);while(n&&ops.ReadWord(n+20u)!=key)n=ops.ReadWord(n+(key>ops.ReadWord(n+20u)?4u:0u));return n;
}
template<class Ops> std::uint32_t OriginalOwnerNextSameKey(std::uint32_t node,Ops& ops){
  const auto next=ops.ReadWord(node+16u);return next&&ops.ReadWord(next+20u)==ops.ReadWord(node+20u)?next:0u;
}
// USA 826C9458: advance cursor before calling the observer. Callback may
// remove future entries through cursor repair or destroy the association.
// Callbacks are synchronous and must preserve owner object lifetime.
template<class Ops> void NotifyOriginalOwnerEntries(std::uint32_t owner,std::uint32_t mode,std::uint32_t cursor,Ops& ops){
  const auto a=ops.ReadWord(owner+4u);if(!a)return;
  auto n=OriginalOwnerExactKey(a,mode,ops);if(!n)return;
  LinkOriginalOwnerCursor(a,cursor,true,ops);
  do{
    ops.WriteWord(cursor,OriginalOwnerNextSameKey(n,ops));
    const auto target=ops.ReadWord(n+24u);
    if(mode)ops.CallOwnerNotification(ops.ReadWord(ops.ReadWord(target)+40u),target,owner,mode);
    else ops.ResetOwnerReference(target);
    if(!ops.ReadWord(owner+4u))break;
    n=ops.ReadWord(cursor);
  }while(n);
  UnlinkOriginalOwnerCursor(owner,cursor,ops);
}
// USA 826C9790: remove ALL nonzero-mode entries for target, preserving mode0.
// Next secondary node and its payload are saved before erasing current.
template<class Ops> void RemoveOriginalOwnerNonzero(std::uint32_t owner,std::uint32_t target,Ops& ops){
  auto a=ops.ReadWord(owner+4u);if(!a)return;
  auto n=OriginalOwnerExactKey(a+8u,target,ops);
  while(n){
    const auto next=OriginalOwnerNextSameKey(n,ops),p=ops.ReadWord(n+24u);
    if(ops.ReadWord(p+20u)){
      RepairOriginalOwnerCursors(owner,p,ops);
      ops.EraseRegistryEntry(ops.ReadWord(owner+4u),p);
      ops.EraseRegistryEntry(ops.ReadWord(owner+4u)+8u,n);
    }
    n=next;
  }
  CleanupOriginalOwnerAssociation(owner,ops);
}
// USA 826C9830: traverse every primary entry, remove nonzero references
// from targets of nonzero modes. Not the reciprocal mode1 removal path.
template<class Ops> void DetachOriginalOwnerReferences(std::uint32_t owner,std::uint32_t cursor,Ops& ops){
  const auto a=ops.ReadWord(owner+4u);if(!a)return;
  auto n=ops.ReadWord(a);if(!n)return;
  LinkOriginalOwnerCursor(a,cursor,false,ops);
  do{
    ops.WriteWord(cursor,ops.ReadWord(n+16u));
    if(ops.ReadWord(n+20u))RemoveOriginalOwnerNonzero(ops.ReadWord(n+24u),owner,ops);
    if(!ops.ReadWord(owner+4u))break;
    n=ops.ReadWord(cursor);
  }while(n);
  UnlinkOriginalOwnerCursor(owner,cursor,ops);
}
// USA 826C9938: original base destructor, not a deleting destructor.
// Separate traversal scratch may be reused sequentially; nested callbacks
// require their own frame. Original vtable words are PPC source identities.
template<class Ops> void DestroyOriginalOwner(std::uint32_t owner,std::uint32_t cursor,Ops& ops){
  const auto a=ops.ReadWord(owner+4u);ops.WriteWord(owner,0x82072ad0u);
  if(a){
    NotifyOriginalOwnerEntries(owner,2u,cursor,ops);
    NotifyOriginalOwnerEntries(owner,0u,cursor,ops);
    DetachOriginalOwnerReferences(owner,cursor,ops);
    const auto remaining=ops.ReadWord(owner+4u);
    if(remaining)DestroyOriginalOwnerAssociation(remaining,1u,ops);
    ops.WriteWord(owner+4u,0u);
  }
  ops.WriteWord(owner,0x82001288u);
}
} // namespace hulk::eor::source_fields
