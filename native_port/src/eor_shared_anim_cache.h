#pragma once
#include "eor_ordered_table_insert.h"
#include <array>
#include <cstdint>

namespace hulk::eor::shared_anim {
// USA 822FDA00..822FDAF8. Two 3-float vectors live at +4/+16 of the
// original 40-byte first payload; its update counter is +28. Native Ops
// supplies the payload, current global counter and the 825F5CC8 operation.
// Only exact-key duplicates are searched, unlike Release (822FDF70).
// A failed lookup leaves both caller vectors untouched.
template<class Ops> bool QueryCachedVectors(const ordered_table::InsertTable& table,
    std::uint32_t key,std::uintptr_t object,std::array<float,3>& first_vector,
    std::array<float,3>& second_vector,std::uintptr_t context,Ops& ops) {
  for(auto* node=table.SearchHint(key);node && node->key==key;node=node->next) {
    if(!node->value)continue;
    auto& payload=ops.First(node->value);
    if(payload.object!=object)continue;
    if(payload.stamp<ops.CurrentStamp()) {
      payload.first_vector=first_vector;
      payload.second_vector=second_vector;
      ops.RefreshVectors(payload.object,payload.first_vector,payload.second_vector,context);
      // The PPC code reloads the global after the dependent call.
      payload.stamp=ops.CurrentStamp();
    }
    first_vector=payload.first_vector;
    second_vector=payload.second_vector;
    return true;
  }
  return false;
}
} // namespace hulk::eor::shared_anim
