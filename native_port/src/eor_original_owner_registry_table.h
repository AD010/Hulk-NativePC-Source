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
#include "eor_ordered_table_insert.h"

namespace hulk::eor::owner_registry {
using ordered_table::InsertNode;
using ordered_table::InsertTable;
// USA 826B1838. Native view; caller must use a fresh or empty table.
inline void InitializeTable(InsertTable& table) noexcept {
  table.head=nullptr;table.root=nullptr;
}
// USA 826B1938. Low byte of allow_duplicate controls rejection of an
// existing key. Storage is requested only after the duplicate check.
// Like the original 826B0C60 path, allocation must succeed when invoked.
template<class Allocate>
InsertNode* InsertEntry(InsertTable& table,std::uint32_t key,std::uint32_t value,std::uint32_t allow_duplicate,Allocate&& allocate){
  auto* hint=table.SearchHint(key);
  if(!(allow_duplicate&255u)&&hint&&hint->key==key)return nullptr;
  auto& node=allocate();table.Insert(node,key,value);return &node;
}
// USA 826B1848. Existing representative returns its payload slot;
// otherwise insert a zero-initialized payload. Native pointer, not PPC ABI.
template<class Allocate>
std::uint32_t* GetOrInsertPayload(InsertTable& table,std::uint32_t key,Allocate&& allocate){
  auto* hint=table.SearchHint(key);
  if(hint&&hint->key==key)return &hint->value;
  auto& node=allocate();table.Insert(node,key,0u);return &node.value;
}
// USA 826B18D0. Update only the representative, not its duplicate chain.
template<class Allocate>
InsertNode* SetOrInsertPayload(InsertTable& table,std::uint32_t key,std::uint32_t value,Allocate&& allocate){
  auto* hint=table.SearchHint(key);
  if(hint&&hint->key==key){hint->value=value;return hint;}
  auto& node=allocate();table.Insert(node,key,value);return &node;
}
// USA 826C92D8 via 826B0918/826B0BE0. secondary is the table at
// owner->association +8, or null when no association exists. Its key
// is the target, payload addresses refer to primary nodes; primary+20
// is the mode. Out arguments are unchanged on failure. Caller must
// hold registry ownership and supply live primary nodes.
template<class ReadMode>
bool FindEntry(const InsertTable* secondary,std::uint32_t mode,std::uint32_t target,std::uint32_t* primary,InsertNode** index,ReadMode&& read_mode){
  if(!secondary)return false;
  auto* node=secondary->SearchHint(target);
  while(node&&node->key==target){
    const auto value=node->value;
    if(read_mode(value)==mode){
      if(primary)*primary=value;
      if(index)*index=node;
      return true;
    }
    node=node->next;
  }
  return false;
}
// USA 826B1050 including duplicate promotion and tree rebalancing;
// native node lifetime is explicitly delegated to the storage owner.
template<class Release>
void EraseEntry(InsertTable& table,InsertNode& node,Release&& release){
  table.Erase(node);release(node);
}
} // namespace hulk::eor::owner_registry
