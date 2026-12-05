#pragma once
#include <cstdint>
#include <stdexcept>

namespace hulk::eor::resource {
// USA 825B6198. Pending-key table owns counters, not resource objects.
// Backend methods must perform the original table and lock operations.
template<class Ops> std::uint32_t RetainPendingKey(std::uint32_t manager,
    std::uint32_t key,Ops& ops) {
  const auto lock=manager+4u,table=manager+40u;
  ops.Lock(lock,0xffffffffu);
  const auto node=ops.FindNode(table,key,0u);
  std::uint32_t count=1u;
  if(node){count=ops.ReadWord(node+24u)+1u;ops.WriteWord(node+24u,count);}
  else ops.InsertKey(table,key,1u,0u);
  ops.Unlock(lock);
  return count;
}
struct OriginalResourceResolution {
  std::uint32_t location=0,argument=0,unused=0,group=0;
};
// USA 825B70D8 (825B7318 supplies mode=1). Logical resource handles;
// not a native resource ABI. Factory/provider/group operations remain
// backend boundaries. Calls are assumed nonthrowing on valid input.
// Do not invent a resource reference count on a successful load: the
// original provider is responsible for initial ownership.
template<class Ops> std::uint32_t AcquireOriginalResource(std::uint32_t manager,
    std::uint32_t key,std::uint32_t factory,std::uint32_t argument,
    std::uint32_t mode,Ops& ops) {
  if(!key)return 0u;
  const auto lock=manager+4u,cache=manager+32u,pending=manager+40u;
  ops.Lock(lock,0xffffffffu);
  if(const auto node=ops.FindNode(cache,key,0u)) {
    const auto resource=ops.ReadWord(node+24u);
    ops.WriteWord(resource+16u,ops.ReadWord(resource+16u)+1u);
    ops.Unlock(lock);
    if(argument) {
      if(!factory)throw std::invalid_argument("cached resource factory argument without factory");
      ops.NotifyFactory(factory,argument,1u);
    }
    return resource;
  }
  ops.Unlock(lock);
  OriginalResourceResolution resolved{0u,argument,0u,0u};
  auto source=factory;
  if(factory)resolved.location=ops.FactoryLocation(factory);
  else {
    if(!(ops.ResolveResource(manager,key,resolved)&255u))return 0u;
    const auto group=ops.FindGroup(manager,resolved.group);
    ops.PrepareGroup(manager,resolved.group,0u);
    source=ops.ReadWord(group+32u);
  }
  RetainPendingKey(manager,key,ops);
  const auto resource=ops.LoadResource(manager,key,source,resolved.location,resolved.argument,mode);
  if(!resource)return 0u;
  ops.Lock(lock,0xffffffffu);
  if(const auto node=ops.FindNode(pending,key,0u)) {
    const auto count=ops.ReadWord(node+24u)-1u;
    if(count)ops.WriteWord(node+24u,count);
    else ops.EraseNode(pending,node);
  }
  ops.WriteWord(resource+8u,manager);ops.WriteWord(resource+12u,key);
  ops.InsertKey(cache,key,resource,0u);
  ops.Unlock(lock);
  ops.PublishResource(resource);
  return resource;
}
} // namespace hulk::eor::resource
