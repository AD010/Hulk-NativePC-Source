#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 826B0918 and 826B0BE0. Original dual event trees use unsigned
// keys. The successor is restricted to the same key. Node+24 is payload.
template<class Ops> std::uint32_t FindOriginalObjectEventNode(std::uint32_t table,std::uint32_t key,std::uint32_t out,Ops& ops){
  for(auto node=ops.ReadWord(table+4u);node;){
    const auto k=ops.ReadWord(node+20u);
    if(k==key){if(out)ops.WriteWord(out,ops.ReadWord(node+24u));return node;}
    node=ops.ReadWord(node+(key>k?4u:0u));
  }
  return 0u;
}
template<class Ops> std::uint32_t NextOriginalObjectEventNode(std::uint32_t node,std::uint32_t out,Ops& ops){
  const auto next=ops.ReadWord(node+16u);if(!next)return 0u;
  const auto a=ops.ReadWord(next+20u),b=ops.ReadWord(node+20u);
  if(a!=b)return 0u;
  if(out)ops.WriteWord(out,ops.ReadWord(next+24u));
  return next;
}
// USA 826C93F8/826C95E8. Concrete tree storage erase/clear and pool
// release remain explicit services. Table+0 is its ordered first node.
template<class Ops> void DeleteOriginalObjectEventTable(std::uint32_t table,Ops& ops){
  ops.ClearOriginalEventTree(table+8u);ops.ClearOriginalEventTree(table);ops.ReleaseVmValue(table,20u,20u);
}
template<class Ops> void ReleaseEmptyOriginalObjectEventTable(std::uint32_t object,Ops& ops){
  const auto table=ops.ReadWord(object+4u);
  if(!ops.ReadWord(table)){if(table)DeleteOriginalObjectEventTable(table,ops);ops.WriteWord(object+4u,0u);}
}
// USA 826C9578. Repair all live cursors referring to an erased node.
// Cursor+4 distinguishes same-key traversal from full ordered traversal.
template<class Ops> void RepairOriginalObjectEventCursors(std::uint32_t object,std::uint32_t node,Ops& ops){
  for(auto cursor=ops.ReadWord(ops.ReadWord(object+4u)+16u);cursor;cursor=ops.ReadWord(cursor+12u)){
    if(ops.ReadWord(cursor)==node){
      if(ops.ReadByte(cursor+4u)){(void)ops.ReadWord(object+4u);ops.WriteWord(cursor,NextOriginalObjectEventNode(node,0u,ops));}
      else ops.WriteWord(cursor,ops.ReadWord(node+16u));
    }
  }
}
// USA 826C9458/826C9830 cursor insertion/removal. The 16-byte scratch
// is a live original-address region, exclusive through nested callbacks.
// A callback can free the table; never unlink through the old pointer.
template<class Ops> void PushOriginalObjectEventCursor(std::uint32_t table,std::uint32_t cursor,bool same_key,Ops& ops){
  ops.WriteByte(cursor+4u,same_key?1u:0u);ops.WriteWord(cursor+12u,0u);
  if(const auto tail=ops.ReadWord(table+16u)){
    const auto first=ops.ReadWord(tail+8u);ops.WriteWord(tail+8u,cursor);ops.WriteWord(cursor+8u,first);ops.WriteWord(first+12u,cursor);
  }else{ops.WriteWord(cursor+8u,cursor);ops.WriteWord(table+16u,cursor);}
}
template<class Ops> void PopOriginalObjectEventCursor(std::uint32_t object,std::uint32_t cursor,Ops& ops){
  if(const auto table=ops.ReadWord(object+4u)){
    const auto previous=ops.ReadWord(cursor+12u),next=ops.ReadWord(cursor+8u);
    if(previous)ops.WriteWord(previous+8u,next);else ops.WriteWord(ops.ReadWord(table+16u)+8u,next);
    if(ops.ReadWord(table+16u)==cursor)ops.WriteWord(table+16u,previous);else ops.WriteWord(next+12u,previous);
  }
}
// USA 826C9458. The zero event resets a reference slot; other kinds
// dispatch listener virtual40. Read next before dispatch; a callback
// may erase it and repair the active cursor, or destroy the table.
template<class Ops> void NotifyOriginalObjectEvent(std::uint32_t object,std::uint32_t kind,std::uint32_t cursor,Ops& ops){
  const auto table=ops.ReadWord(object+4u);if(!table)return;
  auto node=FindOriginalObjectEventNode(table,kind,0u,ops);if(!node)return;
  PushOriginalObjectEventCursor(ops.ReadWord(object+4u),cursor,true,ops);
  do{
    (void)ops.ReadWord(object+4u);ops.WriteWord(cursor,NextOriginalObjectEventNode(node,0u,ops));
    const auto listener=ops.ReadWord(node+24u);
    if(kind)ops.CallOriginalObjectEvent(ops.ReadWord(ops.ReadWord(listener)+40u),listener,object,kind);
    else ops.ResetOwnerReference(listener);
    if(!ops.ReadWord(object+4u))break;
    node=ops.ReadWord(cursor);
  }while(node);
  PopOriginalObjectEventCursor(object,cursor,ops);
}
// USA 826C9790. For a given listener, remove only reverse records whose
// primary kind is nonzero. Two private output words from original stack.
// Tree erase must preserve the saved successor. Table remains valid
// until the final empty-table check.
template<class Ops> void RemoveOriginalObjectNonzeroEvents(std::uint32_t object,std::uint32_t listener,std::uint32_t scratch,Ops& ops){
  const auto table=ops.ReadWord(object+4u);if(!table)return;
  auto reverse=FindOriginalObjectEventNode(table+8u,listener,scratch,ops);
  while(reverse){
    (void)ops.ReadWord(object+4u);const auto next=NextOriginalObjectEventNode(reverse,scratch+4u,ops);
    const auto node=ops.ReadWord(scratch);
    if(ops.ReadWord(node+20u)){
      RepairOriginalObjectEventCursors(object,node,ops);
      const auto current=ops.ReadWord(scratch),primary=ops.ReadWord(object+4u);ops.EraseOriginalEventTreeNode(primary,current);
      ops.EraseOriginalEventTreeNode(ops.ReadWord(object+4u)+8u,reverse);
    }
    ops.WriteWord(scratch,ops.ReadWord(scratch+4u));reverse=next;
  }
  ReleaseEmptyOriginalObjectEventTable(object,ops);
}
// USA 826C92D8/826C9688 (public thunk826C9138). The third argument
// is the subscriber identity, not optional. Removing a nonzero/non-one
// event also removes the reciprocal kind-one registration when no other
// nonzero/non-one registration for this subscriber remains. Scratch
// contains three private output words. Recursive call reuses them only
// after the parent has finished reading its own results.
template<class Ops> void UnregisterOriginalObjectEvent(std::uint32_t object,std::uint32_t kind,std::uint32_t subscriber,std::uint32_t scratch,Ops& ops){
  const auto table=ops.ReadWord(object+4u);if(!table)return;
  auto reverse=FindOriginalObjectEventNode(table+8u,subscriber,scratch,ops);
  while(reverse){
    const auto node=ops.ReadWord(scratch);
    if(ops.ReadWord(node+20u)==kind){
      ops.WriteWord(scratch+4u,node);ops.WriteWord(scratch+8u,reverse);break;
    }
    (void)ops.ReadWord(object+4u);reverse=NextOriginalObjectEventNode(reverse,scratch,ops);
  }
  if(!reverse)return;
  const auto node=ops.ReadWord(scratch+4u);
  RepairOriginalObjectEventCursors(object,node,ops);
  ops.EraseOriginalEventTreeNode(ops.ReadWord(object+4u),node);
  const auto current=ops.ReadWord(object+4u),rev=ops.ReadWord(scratch+8u);
  ops.EraseOriginalEventTreeNode(current+8u,rev);
  if(kind!=0u&&kind!=1u){
    bool keep=false;
    for(auto n=FindOriginalObjectEventNode(ops.ReadWord(object+4u)+8u,subscriber,scratch,ops);n;){
      const auto k=ops.ReadWord(ops.ReadWord(scratch)+20u);
      if(k!=0u&&k!=1u){keep=true;break;}
      (void)ops.ReadWord(object+4u);n=NextOriginalObjectEventNode(n,scratch,ops);
    }
    if(!keep)UnregisterOriginalObjectEvent(subscriber,1u,object,scratch,ops);
  }
  ReleaseEmptyOriginalObjectEventTable(object,ops);
}
// USA 826C9830. Remove reciprocal nonzero-kind registrations on listeners
// of all nonzero events. Scratch 16 bytes and distinct 8-byte output.
// Preserve the full ordered traversal and stop if a callback clears table.
template<class Ops> void RemoveOriginalObjectEventReciprocals(std::uint32_t object,std::uint32_t cursor,std::uint32_t lookup,Ops& ops){
  const auto table=ops.ReadWord(object+4u);if(!table)return;
  auto node=ops.ReadWord(table);if(!node)return;
  PushOriginalObjectEventCursor(table,cursor,false,ops);
  do{
    auto next=ops.ReadWord(node+16u);ops.WriteWord(cursor,next);
    if(ops.ReadWord(node+20u)){
      RemoveOriginalObjectNonzeroEvents(ops.ReadWord(node+24u),object,lookup,ops);
      next=ops.ReadWord(cursor);
    }
    if(!ops.ReadWord(object+4u))break;
    node=next;
  }while(node);
  PopOriginalObjectEventCursor(object,cursor,ops);
}
// USA 826C9938. This destroys the event-bearing base subobject, not
// the whole allocation. Restores original base vtables in order.
struct OriginalObjectEventDestroyScratch {std::uint32_t notify,reciprocals,lookup;};
template<class Ops> void DestroyOriginalObjectEventsNative(std::uint32_t object,OriginalObjectEventDestroyScratch s,Ops& ops){
  const auto table=ops.ReadWord(object+4u);ops.WriteWord(object,0x82072ad0u);
  if(table){
    NotifyOriginalObjectEvent(object,2u,s.notify,ops);NotifyOriginalObjectEvent(object,0u,s.notify,ops);
    RemoveOriginalObjectEventReciprocals(object,s.reciprocals,s.lookup,ops);
    if(const auto current=ops.ReadWord(object+4u))DeleteOriginalObjectEventTable(current,ops);
    ops.WriteWord(object+4u,0u);
  }
  ops.WriteWord(object,0x82001288u);
}
} // namespace hulk::eor::source_fields
