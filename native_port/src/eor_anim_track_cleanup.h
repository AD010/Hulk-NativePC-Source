#pragma once
#include "eor_ordered_table_insert.h"
#include <cstdint>

namespace hulk::eor::shared_anim {
// USA 825F65D0. Destroy non-null payloads head-to-tail, then release
// nodes tail-to-head. Ops owns payloads and native storage. It must not
// mutate the owning table during these calls.
template<class Ops> void DestroyTrackTable(ordered_table::InsertTable& table,Ops& ops) {
  for(auto* node=table.head;node;) {
    auto* next=node->next;
    if(node->value)ops.DestroyTrack(node->value,1u);
    node=next;
  }
  table.ClearNodes([&](ordered_table::InsertNode& node) noexcept {ops.ReleaseNode(node,28u,28u);});
}
// USA 825F4288: scratch is released for every entry before any track
// destructor is called; the secondary table is non-owning.
template<class Ops> void ClearTrackTables(ordered_table::InsertTable& primary,
    ordered_table::InsertTable& secondary,Ops& ops) {
  for(auto* node=primary.head;node;node=node->next)ops.ClearScratch(node->value);
  DestroyTrackTable(primary,ops);
  secondary.ClearNodes([&](ordered_table::InsertNode& node) noexcept {ops.ReleaseNode(node,28u,28u);});
}
// USA 826B19A8 removes only the first exact tree representative.
template<class Ops> void EraseTrackKey(ordered_table::InsertTable& table,
    std::uint32_t key,Ops& ops) {
  auto* node=table.SearchHint(key);
  if(!node || node->key!=key)return;
  table.Erase(*node);
  ops.ReleaseNode(*node,28u,28u);
}
// USA 825F42D8. The callback 825F0DB0 remains a boundary. Read the key
// again after it and after scratch release, as in the original body.
template<class Ops> void RemoveTrack(ordered_table::InsertTable& primary,
    ordered_table::InsertTable& secondary,std::uint32_t track,Ops& ops) {
  if(ops.TrackIndex(track)!=0xffffffffu)ops.ResetTrack(ops.TrackKey(track),-1,0.f);
  ops.ClearScratch(track);
  EraseTrackKey(primary,ops.TrackKey(track),ops);
  EraseTrackKey(secondary,ops.TrackKey(track),ops);
  ops.DestroyTrack(track,1u);
}
// USA 825F4360: exact-key lookup wrapper, not a nearest-key operation.
template<class Ops> bool RemoveTrackByKey(ordered_table::InsertTable& primary,
    ordered_table::InsertTable& secondary,std::uint32_t key,Ops& ops) {
  auto* node=primary.SearchHint(key);
  if(!node || node->key!=key)return false;
  RemoveTrack(primary,secondary,node->value,ops);
  return true;
}
} // namespace hulk::eor::shared_anim
