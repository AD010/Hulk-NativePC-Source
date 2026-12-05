#pragma once
#include "eor_ordered_table_insert.h"
#include "eor_shared_anim_variant.h"
#include <new>
#include <stdexcept>

namespace hulk::eor::shared_anim {
// USA 822FD610..822FD9F8, successful-allocation control flow.
// Ops is an explicit boundary for unrecovered object methods and memory
// owners. This is NOT an original object ABI or a runtime replacement.
// The original dereferences failed allocations; the recovered routine
// rejects null allocations instead. Cleanup after dependent failure is
// not reconstructed: do not install this routine at live callsites yet.
template<class Ops> std::uintptr_t AcquireAnimation(
    ordered_table::InsertTable& first, const ordered_table::InsertTable& second,
    std::uint32_t key,std::uint32_t source,std::uint32_t requested,
    std::uint8_t force_new,Ops& ops) {
  const auto exact=[](const ordered_table::InsertTable& table,std::uint32_t k) {
    auto* node=table.SearchHint(k);
    return node && node->key==k?node:nullptr;
  };
  const auto create=[&](std::uint32_t variant,std::uint32_t last_handle,
                        std::uint32_t count) {
    const auto handle=ops.AllocatePayload(40u,40u); // 826B29A0
    if(!handle)throw std::bad_alloc{};
    auto& payload=ops.First(handle);
    payload.references=0;payload.stamp=0;payload.variant=variant;
    const auto allocation=ops.AllocateObject(164u,5u);
    if(!allocation)throw std::bad_alloc{};
    payload.object=ops.ConstructObject(allocation); // 825F3D20
    if(!payload.object)throw std::runtime_error("Null animation constructor result");
    ops.SetSource(payload.object,source); // 825F4810
    if(key)ops.AttachKey(payload.object,0u,key,0u); // 825F43A8
    if(last_handle) {
      auto& previous=ops.First(last_handle);
      const float phase=ops.ReadPhase(previous.object,0u); // 825F1320
      ops.SetPhase(payload.object,0u,VariantPhase(previous.variant,variant,count,phase),0u,0u); // 825F1400
    }
    first.Insert(ops.AllocateNode(28u,28u),key,handle); // 826B1938, duplicate flag 1
    return handle;
  };
  std::uint32_t handle=0;
  if(force_new)handle=create(0,0,0);
  else if(requested<=1u) {
    if(exact(second,key))return 0;
    if(const auto* existing=exact(first,key))handle=existing->value;
    else handle=create(0,0,0);
  } else {
    std::array<VariantSlot,10> slots{};
    std::uint32_t last_handle=0;
    for(auto* node=exact(first,key);node && node->key==key;node=node->next) {
      last_handle=node->value;
      if(!last_handle)throw std::invalid_argument("Null original animation variant payload");
      const auto& payload=ops.First(last_handle);
      slots.at(payload.variant)={last_handle,payload.references};
    }
    const auto count=requested<10u?requested:10u;
    const auto choice=SelectVariant(slots,count);
    handle=choice.create?create(choice.index,last_handle,count):choice.handle;
  }
  if(!handle)throw std::invalid_argument("Null original animation payload");
  auto& payload=ops.First(handle);
  ++payload.references;
  return payload.object;
}
} // namespace hulk::eor::shared_anim
