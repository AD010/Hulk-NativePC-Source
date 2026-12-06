#pragma once
#include "eor_ordered_table_insert.h"
#include <mutex>

namespace hulk::eor::shared_anim {
// Native form of USA 825B6120 / 825B6198. Uses the recovered ordered
// table and caller-owned node storage, not guest pointers or 28-byte
// allocations. The caller supplies a recursive native lock shared with
// other access to this table. These functions do not own the manager.
// The lower allocation policy and callback/lifetime integration remain
// separate. Ops must not mutate this table during node allocation/free.
template<class Lock,class Ops> std::uint32_t ReleaseNativeAuxiliaryReference(
    ordered_table::InsertTable& table,Lock& lock,std::uint32_t key,Ops& ops) {
  const std::lock_guard<Lock> guard(lock);
  auto* node=table.SearchHint(key);
  if(!node || node->key!=key)return 0u;
  const auto old=node->value;
  if(old-1u)node->value=old-1u;
  else {
    table.Erase(*node);
    ops.ReleaseReferenceNode(*node);
  }
  return old;
}
template<class Lock,class Ops> std::uint32_t RetainNativeAuxiliaryReference(
    ordered_table::InsertTable& table,Lock& lock,std::uint32_t key,Ops& ops) {
  const std::lock_guard<Lock> guard(lock);
  auto* node=table.SearchHint(key);
  if(node && node->key==key)return ++node->value;
  // The original returns 1 even if the lower allocator returns null.
  if(auto* fresh=ops.AllocateReferenceNode())table.Insert(*fresh,key,1u);
  return 1u;
}
} // namespace hulk::eor::shared_anim
