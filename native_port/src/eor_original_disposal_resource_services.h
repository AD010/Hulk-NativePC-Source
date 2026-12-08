#pragma once
#include "eor_original_async_disposal_lifecycle.h"
#include "eor_original_owner_registry_storage.h"

namespace hulk::eor::source_fields {
// USA 826B0918. Unsigned source key and exact child layout; no host cache.
template<class Ops> std::uint32_t FindOriginalDisposalResourceNode(std::uint32_t tree,std::uint32_t key,Ops& ops){
  auto node=ops.ReadWord(tree+4u);
  while(node){const auto k=ops.ReadWord(node+20u);if(k==key)return node;node=ops.ReadWord(node+(key>k?4u:0u));}
  return 0u;
}
// USA 825B6120: return previous pending count; erase only on transition 1->0.
// The source permits unsigned wrap; valid live service counts must be positive.
template<class Ops,class Tree> std::uint32_t ConsumeOriginalDisposalRequest(std::uint32_t owner,std::uint32_t key,Ops& ops,Tree& tree){
  ops.LockOriginalDisposalTicket(owner+4u,0xffffffffu);
  const auto node=FindOriginalDisposalResourceNode(owner+40u,key,ops);
  std::uint32_t count=0u;
  if(node){count=ops.ReadWord(node+24u);if(count==1u)tree.EraseRegistryEntry(owner+40u,node);else ops.WriteWord(node+24u,count-1u);}
  ops.UnlockOriginalDisposalTicket(owner+4u);return count;
}
// USA 825B6198. Mandatory successful node allocation in live source service.
template<class Ops,class Tree> std::uint32_t ReserveOriginalDisposalRequest(std::uint32_t owner,std::uint32_t key,Ops& ops,Tree& tree){
  ops.LockOriginalDisposalTicket(owner+4u,0xffffffffu);
  const auto node=FindOriginalDisposalResourceNode(owner+40u,key,ops);
  std::uint32_t count=1u;
  if(node){count=ops.ReadWord(node+24u)+1u;ops.WriteWord(node+24u,count);}
  else (void)tree.InsertRegistryEntry(owner+40u,key,1u,0u);
  ops.UnlockOriginalDisposalTicket(owner+4u);return count;
}
// USA 825B6218. Branch on presence of the loaded NODE, not its value.
// A live loaded entry has nonzero resource pointer. A miss reports pending
// count without consuming it; a hit consumes it and acquires a reference
// only if a pending entry exists (including original wrap semantics).
template<class Ops,class Tree> OriginalDisposalResourceLookup LookupOriginalDisposalResource(std::uint32_t owner,std::uint32_t key,Ops& ops,Tree& tree){
  OriginalDisposalResourceLookup result{0u,0u};
  ops.LockOriginalDisposalTicket(owner+4u,0xffffffffu);
  const auto loaded=FindOriginalDisposalResourceNode(owner+32u,key,ops);
  if(loaded)result.resource=ops.ReadWord(loaded+24u);
  const auto pending=FindOriginalDisposalResourceNode(owner+40u,key,ops);
  if(pending){
    result.existing_count=ops.ReadWord(pending+24u);
    if(loaded){if(result.existing_count==1u)tree.EraseRegistryEntry(owner+40u,pending);else ops.WriteWord(pending+24u,result.existing_count-1u);
      ops.WriteWord(result.resource+16u,ops.ReadWord(result.resource+16u)+1u);}
  }
  ops.UnlockOriginalDisposalTicket(owner+4u);return result;
}
// USA 825B5B70 is a tail dispatch through owner vtable+24.
template<class Ops> std::uint32_t LoadOriginalDisposalResource(std::uint32_t owner,std::uint32_t request,std::uint32_t count,Ops& ops){
  return ops.CallOriginalResourceLoadVirtual(ops.ReadWord(ops.ReadWord(owner)+24u),owner,request,count);
}
// USA 825B62E0; first consume pending request, then only on zero execute
// virtual64, lock and decrement refs; at zero remove keyed loaded node
// before unlock and virtual60. Virtuals may mutate the resource's fields.
template<class Ops,class Tree> void ReleaseOriginalOwnedDisposalResource(std::uint32_t owner,std::uint32_t resource,Ops& ops,Tree& tree){
  if(ConsumeOriginalDisposalRequest(owner,ops.ReadWord(resource+12u),ops,tree))return;
  ops.CallOriginalResourceLifecycleVirtual(ops.ReadWord(ops.ReadWord(resource)+64u),resource);
  ops.LockOriginalDisposalTicket(owner+4u,0xffffffffu);
  const auto count=ops.ReadWord(resource+16u)-1u;ops.WriteWord(resource+16u,count);
  if(!count){const auto node=FindOriginalDisposalResourceNode(owner+32u,ops.ReadWord(resource+12u),ops);if(node)tree.EraseRegistryEntry(owner+32u,node);}
  ops.UnlockOriginalDisposalTicket(owner+4u);
  if(!count)ops.CallOriginalResourceLifecycleVirtual(ops.ReadWord(ops.ReadWord(resource)+60u),resource);
}
// USA 825CBFD0. Ownerless resource has the same virtual sequence without lock.
template<class Ops,class Tree> void ReleaseOriginalDisposalResource(std::uint32_t resource,Ops& ops,Tree& tree){
  const auto owner=ops.ReadWord(resource+8u);
  if(owner){ReleaseOriginalOwnedDisposalResource(owner,resource,ops,tree);return;}
  ops.CallOriginalResourceLifecycleVirtual(ops.ReadWord(ops.ReadWord(resource)+64u),resource);
  const auto count=ops.ReadWord(resource+16u)-1u;ops.WriteWord(resource+16u,count);
  if(!count)ops.CallOriginalResourceLifecycleVirtual(ops.ReadWord(ops.ReadWord(resource)+60u),resource);
}
// USA 825B5FB0. Insert with duplicate rejection; original discards result.
// Unlock before virtual40 and final release, which can enter the lock again.
template<class Ops,class Tree> void PublishOriginalDisposalResource(std::uint32_t owner,std::uint32_t resource,std::uint32_t key,Ops& ops,Tree& tree){
  ops.LockOriginalDisposalTicket(owner+4u,0xffffffffu);
  ops.WriteWord(resource+8u,owner);ops.WriteWord(resource+12u,key);
  (void)tree.InsertRegistryEntry(owner+32u,key,resource,0u);
  ops.UnlockOriginalDisposalTicket(owner+4u);
  ops.CallOriginalResourceLifecycleVirtual(ops.ReadWord(ops.ReadWord(resource)+40u),resource);
  ReleaseOriginalDisposalResource(resource,ops,tree);
}
// Reuse the previously recovered 28-byte registry implementation, not a
// second cache. Resource-specific virtuals remain explicit host services.
template<class Ops> class OriginalDisposalResourceServices {
  Ops& ops;
  OriginalOwnerRegistryStorage<Ops> tree;
 public:
  explicit OriginalDisposalResourceServices(Ops& o):ops(o),tree(o){}
  OriginalDisposalResourceLookup CallOriginalDisposalResourceLookup(std::uint32_t owner,std::uint32_t key){return LookupOriginalDisposalResource(owner,key,ops,tree);}
  std::uint32_t CallOriginalDisposalResourceLoad(std::uint32_t owner,std::uint32_t request,std::uint32_t count){return LoadOriginalDisposalResource(owner,request,count,ops);}
  void CallOriginalDisposalResourcePublish(std::uint32_t owner,std::uint32_t resource,std::uint32_t key){PublishOriginalDisposalResource(owner,resource,key,ops,tree);}
  std::uint32_t Reserve(std::uint32_t owner,std::uint32_t key){return ReserveOriginalDisposalRequest(owner,key,ops,tree);}
  void Release(std::uint32_t resource){ReleaseOriginalDisposalResource(resource,ops,tree);}
};
// Case 3 now uses actual source-width tree operations. All other cases
// retain checkpoint155's dispatch and callbacks. No live hook installed.
template<class Ops> OriginalDisposalWorkerResult ExecuteOriginalDisposalResourceWorkerStep(std::uint32_t service,std::uint32_t scratch,Ops& ops){
  if(!DequeueOriginalDisposalRing(service+3212u,scratch,1u,ops))return OriginalDisposalWorkerResult::NoCommand;
  const auto cmd=ops.ReadWord(scratch);
  if(ops.ReadWord(cmd)==3u){OriginalDisposalResourceServices<Ops> services(ops);LoadOriginalDisposalResourceCommandWithServices(cmd,ops,services);return OriginalDisposalWorkerResult::Continue;}
  return ExecuteOriginalDisposalCompleteCommand(service,cmd,ops);
}
} // namespace hulk::eor::source_fields
