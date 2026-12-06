#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 826B1938..826B19A4. The original searches an unsigned key,
// retains the last visited node on miss, and checks only the low byte
// of allow_duplicate. The allocating insert body is 826B0C60.
template<class Ops> std::uint32_t InsertOriginalAssociationTree(std::uint32_t table,
    std::uint32_t key,std::uint32_t value,std::uint32_t allow_duplicate,Ops& ops) {
  auto node=ops.ReadWord(table+4u);
  std::uint32_t hint=0;
  while(node) {
    hint=node;
    const auto current=ops.ReadWord(node+20u);
    if(current==key)break;
    node=ops.ReadWord(node+(key<current?0u:4u));
  }
  if(!(allow_duplicate&0xffu) && hint && ops.ReadWord(hint+20u)==key)return 0u;
  return ops.InsertAssociationNode(table,hint,key,value);
}
// USA 826B0B00 and 826B16D8. Capture the predecessor before releasing
// the current 28-byte node. No payload destruction or balancing occurs.
// Release must not mutate the table; live list links are a precondition.
template<class Ops> void ClearOriginalAssociationTree(std::uint32_t table,Ops& ops) {
  const auto head=ops.ReadWord(table);
  auto node=head?ops.ReadWord(head+12u):0u;
  while(node) {
    const auto previous=node==ops.ReadWord(table)?0u:ops.ReadWord(node+12u);
    ops.ReleaseAssociationStorage(node,28u,28u);
    node=previous;
  }
  ops.WriteWord(table,0u);
  ops.WriteWord(table+4u,0u);
}
// USA 826C93F8..826C9454: secondary then primary tree; bit 0 alone
// selects deallocation. Observer head +16 is not cleared by this body.
// The original returns the table token even after releasing its storage.
template<class Ops> std::uint32_t DestroyOriginalAssociationTable(std::uint32_t table,
    std::uint32_t flags,Ops& ops) {
  ClearOriginalAssociationTree(table+8u,ops);
  ClearOriginalAssociationTree(table,ops);
  if(flags&1u)ops.ReleaseAssociationStorage(table,20u,20u);
  return table;
}
} // namespace hulk::eor::source_fields
