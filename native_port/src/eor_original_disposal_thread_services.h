#pragma once
#include "eor_original_disposal_resource_services.h"

namespace hulk::eor::source_fields {
inline constexpr std::uint32_t OriginalThreadList=0x82ed3138u;
struct OriginalThreadCreateResult {std::uint32_t handle,id;};
enum class OriginalThreadExitResult {Returned, SelfTerminationRequested};
// USA 826CD440: clear stack ownership only after the optional tagged free.
template<class Ops> void ClearOriginalThreadStack(std::uint32_t worker,Ops& ops){
  if(ops.ReadByte(worker+20u)){ops.CallOriginalDisposalTaggedFree(ops.ReadWord(worker+12u));ops.WriteByte(worker+20u,0u);}
  ops.WriteWord(worker+12u,0u);ops.WriteWord(worker+16u,0u);
}
// USA 826CD768/826CD820. The head stores the tail in its +68 field.
// Original list mutation has no internal lock: external serialization required.
template<class Ops> void LinkOriginalThread(std::uint32_t worker,Ops& ops){
  ops.WriteWord(worker+72u,0u);const auto head=ops.ReadWord(OriginalThreadList);
  if(head){const auto tail=ops.ReadWord(head+68u);ops.WriteWord(head+68u,worker);ops.WriteWord(worker+68u,tail);ops.WriteWord(tail+72u,worker);}
  else{ops.WriteWord(worker+68u,worker);ops.WriteWord(OriginalThreadList,worker);}
}
// USA 826CD768. The source links even on failed creation. Caller must not
// treat a failed start as an unlinked object. Priority index must be valid.
template<class Ops> bool StartOriginalThread(std::uint32_t worker,std::uint32_t priority,std::uint32_t stack,Ops& ops){
  ClearOriginalThreadStack(worker,ops);LinkOriginalThread(worker,ops);
  const OriginalThreadCreateResult created=ops.CallOriginalThreadCreate(0u,stack,0x826cd498u,worker,4u);
  ops.WriteWord(worker+4u,created.handle);if(!created.handle)return false;
  ops.CallOriginalThreadPriority(created.handle,ops.ReadWord(0x82072e18u+4u*priority));
  const auto handle=ops.ReadWord(worker+4u);ops.WriteWord(worker+8u,created.id);
  ops.CallOriginalThreadResume(handle,0u);return true;
}
// USA 826CD988. Walk the actual list, not a separate native ID map.
template<class Ops> std::uint32_t FindOriginalThread(std::uint32_t id,Ops& ops){
  for(auto p=ops.ReadWord(OriginalThreadList);p;p=ops.ReadWord(p+72u))if(ops.ReadWord(p+8u)==id)return p;
  return 0u;
}
// USA 826CD8D8. External path queries exit code, NOT a join/wait. Host
// must guarantee no concurrent use before release. Self exit does not
// return in the original; a returning test hook is reported explicitly.
template<class Ops> OriginalThreadExitResult ExitOriginalThread(std::uint32_t worker,Ops& ops){
  const auto next=ops.ReadWord(worker+72u),prev=ops.ReadWord(worker+68u);
  if(next)ops.WriteWord(next+68u,prev);else ops.WriteWord(ops.ReadWord(OriginalThreadList)+68u,prev);
  if(ops.ReadWord(OriginalThreadList)==worker)ops.WriteWord(OriginalThreadList,next);else ops.WriteWord(prev+72u,next);
  const auto id=ops.CallOriginalThreadCurrentId();const auto own=ops.ReadWord(worker+8u),handle=ops.ReadWord(worker+4u);
  if(own==id){ops.CallOriginalDisposalCloseHandle(handle);ops.WriteWord(worker+4u,0u);ops.WriteWord(worker+8u,0u);ops.CallOriginalThreadSelfExit(0u);return OriginalThreadExitResult::SelfTerminationRequested;}
  (void)ops.CallOriginalThreadExitCode(handle);ops.CallOriginalDisposalCloseHandle(ops.ReadWord(worker+4u));
  ops.WriteWord(worker+4u,0u);ops.WriteWord(worker+8u,0u);ClearOriginalThreadStack(worker,ops);return OriginalThreadExitResult::Returned;
}
// USA 826B9708 ->826B95D8 -> virtual8 ->826C3598. Both calls to
// 826C01C8 are literal blr. Virtual8 yields a nonnull class descriptor;
// each parent is at +24, with valid acyclic source chain required.
template<class Ops> std::uint32_t ResolveOriginalDisposalResource(std::uint32_t object,std::uint32_t target,Ops& ops){
  if(!object)return 0u;
  auto descriptor=ops.CallOriginalResourceTypeVirtual(ops.ReadWord(ops.ReadWord(object)+8u),object);
  do{if(descriptor==target)return object;descriptor=ops.ReadWord(descriptor+24u);}while(descriptor);
  return 0u;
}
// Host composition of recovered cases 2 and 6. A self-exit hook may return
// only in a test; Stop still prevents the caller from reusing the ring.
template<class Ops> OriginalDisposalWorkerResult ExecuteOriginalDisposalOwnedWorkerCommand(std::uint32_t service,std::uint32_t cmd,Ops& ops){
  const auto opcode=ops.ReadWord(cmd);
  if(opcode==2u){OriginalOwnerRegistryStorage<Ops> tree(ops);StopOriginalDisposalWorkerWithServices(service+4u,cmd,ops,[&](auto t,auto node){tree.EraseRegistryEntry(t,node);},[&](auto w){(void)ExitOriginalThread(w,ops);});return OriginalDisposalWorkerResult::Stop;}
  if(opcode==6u){OriginalDisposalResourceServices<Ops> resources(ops);ExecuteOriginalDisposalResolveCommand(service+4u,cmd,ops,[&](auto p,auto t){return ResolveOriginalDisposalResource(p,t,ops);},[&](auto r){resources.Release(r);});return OriginalDisposalWorkerResult::Continue;}
  if(opcode==3u){OriginalDisposalResourceServices<Ops> resources(ops);LoadOriginalDisposalResourceCommandWithServices(cmd,ops,resources);return OriginalDisposalWorkerResult::Continue;}
  return ExecuteOriginalDisposalCompleteCommand(service,cmd,ops);
}
template<class Ops> OriginalDisposalWorkerResult ExecuteOriginalDisposalOwnedWorkerStep(std::uint32_t service,std::uint32_t scratch,Ops& ops){
  if(!DequeueOriginalDisposalRing(service+3212u,scratch,1u,ops))return OriginalDisposalWorkerResult::NoCommand;
  return ExecuteOriginalDisposalOwnedWorkerCommand(service,ops.ReadWord(scratch),ops);
}
} // namespace hulk::eor::source_fields
