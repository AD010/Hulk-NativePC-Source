#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 826C9370 and 826C93A8. Intrusive observer nodes use +8 for
// predecessor (tail on head), +12 for successor, unlike VM frames.
// Valid list membership and live node storage are caller preconditions.
template<class Ops> void AppendOriginalAssociationObserver(std::uint32_t list,
    std::uint32_t node,Ops& ops) {
  ops.WriteWord(node+12u,0u);
  const auto head=ops.ReadWord(list);
  if(head) {
    const auto tail=ops.ReadWord(head+8u);
    ops.WriteWord(head+8u,node);
    ops.WriteWord(node+8u,tail);
    ops.WriteWord(tail+12u,node);
  } else {
    ops.WriteWord(node+8u,node);
    ops.WriteWord(list,node);
  }
}
template<class Ops> void EraseOriginalAssociationObserver(std::uint32_t list,
    std::uint32_t node,Ops& ops) {
  const auto next=ops.ReadWord(node+12u),previous=ops.ReadWord(node+8u);
  if(next)ops.WriteWord(next+8u,previous);
  else ops.WriteWord(ops.ReadWord(list)+8u,previous);
  if(ops.ReadWord(list)==node)ops.WriteWord(list,next);
  else ops.WriteWord(previous+12u,next);
}
// USA 826B0918 and 826B0BE0. The original tree uses unsigned keys,
// left child +0, right +4, list successor +16, key +20 and payload +24.
// The next-key iterator returns zero on a differing successor key.
template<class Ops> std::uint32_t FindOriginalAssociationEntry(std::uint32_t table,
    std::uint32_t key,std::uint32_t output,Ops& ops) {
  auto node=ops.ReadWord(table+4u);
  while(node) {
    const auto current=ops.ReadWord(node+20u);
    if(current==key) {
      if(output)ops.WriteWord(output,ops.ReadWord(node+24u));
      return node;
    }
    node=ops.ReadWord(node+(key<current?0u:4u));
  }
  return 0u;
}
template<class Ops> std::uint32_t NextOriginalAssociationEntry(std::uint32_t node,
    std::uint32_t output,Ops& ops) {
  const auto next=ops.ReadWord(node+16u);
  if(!next || ops.ReadWord(next+20u)!=ops.ReadWord(node+20u))return 0u;
  if(output)ops.WriteWord(output,ops.ReadWord(next+24u));
  return next;
}
// USA 826C9578: repair active iteration cursors before removal of an
// association record. Byte +4 selects same-key versus unrestricted successor.
template<class Ops> void RepairOriginalAssociationObservers(std::uint32_t owner,
    std::uint32_t removed,Ops& ops) {
  auto observer=ops.ReadWord(ops.ReadWord(owner+4u)+16u);
  while(observer) {
    if(ops.ReadWord(observer)==removed) {
      const auto next=ops.ReadByte(observer+4u)?
          NextOriginalAssociationEntry(removed,0u,ops):
          ops.ReadWord(removed+16u);
      ops.WriteWord(observer,next);
    }
    observer=ops.ReadWord(observer+12u);
  }
}
// USA 826C95E8: requires nonnull backing table on entry, as original
// reads its first word before the redundant null check. Destructor is
// a boundary, and the owner pointer is cleared only after destruction.
template<class Ops> void RetireEmptyOriginalAssociationTable(std::uint32_t owner,Ops& ops) {
  const auto table=ops.ReadWord(owner+4u);
  if(!ops.ReadWord(table)) {
    if(table)ops.DestroyAssociationTable(table,1u);
    ops.WriteWord(owner+4u,0u);
  }
}
// USA 826C92D8: scan candidates of a single key for the requested type.
// The lookup routines write the record address into a scratch output
// slot and return the iterator token independently. Preserve that ABI.
template<class Ops> std::uint32_t FindOriginalAssociationOfType(std::uint32_t owner,
    std::uint32_t type,std::uint32_t key,std::uint32_t out_record,
    std::uint32_t out_iterator,std::uint32_t scratch,Ops& ops) {
  const auto table=ops.ReadWord(owner+4u);
  if(!table)return 0u;
  auto iterator=FindOriginalAssociationEntry(table+8u,key,scratch,ops);
  while(iterator) {
    const auto record=ops.ReadWord(scratch);
    if(ops.ReadWord(record+20u)==type) {
      if(out_record)ops.WriteWord(out_record,record);
      if(out_iterator)ops.WriteWord(out_iterator,iterator);
      return 1u;
    }
    iterator=NextOriginalAssociationEntry(iterator,scratch,ops);
  }
  return 0u;
}
} // namespace hulk::eor::source_fields
