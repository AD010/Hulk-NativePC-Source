#pragma once
#include "eor_ordered_table_insert.h"
#include <cstdint>

namespace hulk::eor::shared_anim {
// The ordered table's uint32_t values are opaque payload handles, not host
// addresses. Ops resolves them to native payloads and supplies destruction
// and storage release. Do not reinterpret original PPC addresses on x64.
struct FirstPayload { std::uintptr_t object; std::uint32_t references; };
struct SecondPayload { std::uintptr_t first, second; };
struct Lifecycle {
  ordered_table::InsertTable first, second;
  enum class ReleaseResult { NotFound, Retained, Destroyed };

  // USA 822FDF70. Search exact key, then walk the ENTIRE remaining chain,
  // including greater keys. Null payloads are skipped. Counter wraps as PPC.
  template<class Ops> ReleaseResult Release(std::uint32_t key,
      std::uintptr_t object, Ops& ops) {
    auto* node=first.SearchHint(key);
    if(!node || node->key!=key)return ReleaseResult::NotFound;
    for(;node;node=node->next){
      const auto handle=node->value;
      if(!handle)continue;
      auto& payload=ops.First(handle);
      if(payload.object!=object)continue;
      if(--payload.references)return ReleaseResult::Retained;
      if(payload.object)ops.Destroy(payload.object,1u);
      ops.ReleasePayload(handle,40u,40u);
      first.Erase(*node);
      ops.ReleaseNode(*node,28u,28u);
      return ReleaseResult::Destroyed;
    }
    return ReleaseResult::NotFound;
  }

  // USA 822FE038. A non-null payload is an original precondition. The two
  // pointer releases are separate calls, even if a pointer is null.
  template<class Ops> void ClearSecondPayloads(Ops& ops) {
    for(auto* node=second.head;node;){
      auto* next=node->next;
      const auto handle=node->value;
      ops.ReleaseAux(ops.Second(handle).first);
      ops.ReleaseAux(ops.Second(handle).second);
      ops.ReleasePayload(handle,16u,16u);
      node=next;
    }
    ClearNodes(second,ops);
  }

  // USA 822FDED0 body, excluding native C++ vptr transitions. This does NOT
  // release auxiliary payloads or consult first payload reference counts.
  // Original caller must arrange auxiliary cleanup separately.
  template<class Ops> void DestroyTables(Ops& ops) {
    for(auto* node=first.head;node;){
      auto* next=node->next;
      const auto handle=node->value;
      const auto object=ops.First(handle).object;
      if(object)ops.Destroy(object,1u);
      ops.ReleasePayload(handle,40u,40u);
      node=next;
    }
    ClearNodes(first,ops);
    ClearNodes(second,ops);
    ClearNodes(first,ops);
  }
 private:
  template<class Ops> static void ClearNodes(ordered_table::InsertTable& table,Ops& ops) {
    table.ClearNodes([&](ordered_table::InsertNode& n) noexcept {
      ops.ReleaseNode(n,28u,28u);
    });
  }
};
} // namespace hulk::eor::shared_anim
