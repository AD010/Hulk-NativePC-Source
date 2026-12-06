#pragma once
#include "eor_original_vm_association_nodes.h"
#include <initializer_list>

namespace hulk::eor::source_fields {
// USA 826C9694..826C9784. Original removes the record from the
// primary tree before the secondary iterator. Repair observers first.
// Tree balancing, allocator and destructor remain explicit boundaries.
// Scratch is source stack storage (at least 12 bytes per recursion level).
// Valid finite reciprocal links and live backing tables are required.
template<class Ops> void RemoveOriginalVmAssociation(std::uint32_t owner,
    std::uint32_t type,std::uint32_t key,std::uint32_t scratch,Ops& ops) {
  if(!FindOriginalAssociationOfType(owner,type,key,scratch+4u,scratch+8u,scratch,ops))return;
  const auto record=ops.ReadWord(scratch+4u);
  RepairOriginalAssociationObservers(owner,record,ops);
  ops.EraseAssociationTree(ops.ReadWord(owner+4u),record);
  ops.EraseAssociationTree(ops.ReadWord(owner+4u)+8u,ops.ReadWord(scratch+8u));
  if(type!=0u && type!=1u) {
    auto iterator=FindOriginalAssociationEntry(ops.ReadWord(owner+4u)+8u,key,scratch,ops);
    bool remaining=false;
    while(iterator) {
      const auto other=ops.ReadWord(ops.ReadWord(scratch)+20u);
      if(other!=0u && other!=1u) {remaining=true;break;}
      iterator=NextOriginalAssociationEntry(iterator,scratch,ops);
    }
    if(!remaining)RemoveOriginalVmAssociation(key,1u,owner,scratch+16u,ops);
  }
  RetireEmptyOriginalAssociationTable(owner,ops);
}
// USA 826C99D4..826C9AA8. The first insertion is keyed by type;
// the second maps key to the returned primary node. Types other than
// 0/1 require a reciprocal type-1 record unless one already exists.
// Original allocation failure proceeds with a null table; successful
// backing allocation is a precondition, not a modeled safe fallback.
template<class Ops> void AddOriginalVmAssociation(std::uint32_t owner,
    std::uint32_t type,std::uint32_t key,std::uint32_t scratch,Ops& ops) {
  for(;;) {
    if(!ops.ReadWord(owner+4u)) {
      const auto table=ops.AllocateAssociationTable(20u,20u);
      if(table) {
        for(unsigned offset: {0u,4u,8u,12u,16u})ops.WriteWord(table+offset,0u);
      }
      ops.WriteWord(owner+4u,table);
    }
    const auto record=ops.InsertAssociationTree(ops.ReadWord(owner+4u),type,key,1u);
    ops.InsertAssociationTree(ops.ReadWord(owner+4u)+8u,key,record,1u);
    if(type==0u || type==1u || FindOriginalAssociationOfType(key,1u,owner,0u,0u,scratch,ops))return;
    const auto old=owner;owner=key;key=old;type=1u;
  }
}
} // namespace hulk::eor::source_fields
