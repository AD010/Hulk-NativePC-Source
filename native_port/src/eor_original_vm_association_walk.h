#pragma once
#include "eor_original_vm_association_nodes.h"

namespace hulk::eor::source_fields {
// USA 826C9464..826C9570. The observer lives on the caller's stack:
// cursor +0, same-key byte +4, predecessor +8, successor +12.
// Advance before the callback; it may erase the next node or retire
// the entire table. Callers supply distinct scratch for nested walks.
// Callback ABI boundaries are original virtual slot +40 and 826B3960.
template<class Ops> void WalkOriginalVmAssociations(std::uint32_t owner,
    std::uint32_t type_or_context,std::uint32_t observer,Ops& ops) {
  auto table=ops.ReadWord(owner+4u);
  if(!table)return;
  auto node=FindOriginalAssociationEntry(table,type_or_context,0u,ops);
  if(!node)return;
  ops.WriteByte(observer+4u,1u);
  AppendOriginalAssociationObserver(table+16u,observer,ops);
  do {
    ops.WriteWord(observer,NextOriginalAssociationEntry(node,0u,ops));
    const auto payload=ops.ReadWord(node+24u);
    if(type_or_context) {
      const auto method=ops.ReadWord(ops.ReadWord(payload)+40u);
      ops.CallAssociationVirtual(method,payload,owner,type_or_context);
    } else ops.CallAssociationReset(payload);
    if(!ops.ReadWord(owner+4u))break;
    node=ops.ReadWord(observer);
  } while(node);
  table=ops.ReadWord(owner+4u);
  if(table)EraseOriginalAssociationObserver(table+16u,observer,ops);
}
} // namespace hulk::eor::source_fields
