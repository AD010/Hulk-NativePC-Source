#pragma once
#include "eor_original_async_disposal_commands.h"

namespace hulk::eor::source_fields {
enum class OriginalDisposalWorkerResult { NoCommand, Continue, Stop, Unhandled };
struct OriginalDisposalResourceLookup { std::uint32_t resource, existing_count; };
// USA 826DCF80: close the actual handle before clearing the source slot.
template<class Ops> void CloseOriginalDisposalSemaphore(std::uint32_t semaphore,Ops& ops){
  ops.CallOriginalDisposalCloseHandle(ops.ReadWord(semaphore));ops.WriteWord(semaphore,0u);
}
// USA 826DD248. Caller must quiesce other ring producers before teardown.
// The source does not drain or free pending commands here.
template<class Ops> void DestroyOriginalDisposalRing(std::uint32_t queue,Ops& ops){
  ops.WriteWord(queue+24u,0u);
  CloseOriginalDisposalSemaphore(queue,ops);CloseOriginalDisposalSemaphore(queue+8u,ops);
  if(ops.ReadByte(queue+36u)){ops.CallOriginalDisposalTaggedFree(ops.ReadWord(queue+32u));ops.WriteByte(queue+36u,0u);}
}
// USA 8260F2B8, flags=1 call from case3. Descriptor release is synchronous.
template<class Ops> void DeleteOriginalDisposalResourceRequest(std::uint32_t request,Ops& ops){
  ops.CallOriginalDisposalDescriptorRelease(ops.ReadWord(request));
  ops.WriteWord(request,0u);ops.WriteWord(request+8u,0u);ops.WriteWord(request+4u,0u);
  ops.ReleaseVmValue(request,12u,12u);
}
// Owned manager state retirement from USA 8260E44C, independent of
// transport teardown and the thread-exit ABI. Caller must quiesce access.
template<class Ops,class Erase> void RetireOriginalDisposalManagerState(std::uint32_t worker,Ops& ops,Erase erase){
  const auto tree=worker+3172u;
  for(;;){const auto root=ops.ReadWord(tree);const auto node=root?ops.ReadWord(root+12u):0u;
    if(!node)break;
    ops.CallOriginalDisposalDescriptorRelease(ops.ReadWord(node+24u));
    erase(tree,node);
  }
  ops.CallOriginalDisposalTaggedFree(ops.ReadWord(worker+3160u));
  ops.WriteWord(worker+3160u,0u);ops.WriteWord(worker+3168u,0u);ops.WriteWord(worker+3164u,0u);
  ops.WriteByte(worker+80u,0u);ops.WriteWord(0x82e72ddcu,0u);
}
// USA 8260E44C. Tree erasure and thread exit are explicit services. The
// caller must not resume the queue after Stop (the source clears loop flag).
// The thread-exit service may not return on the worker's own thread.
template<class Ops,class Erase,class Exit> void StopOriginalDisposalWorkerWithServices(std::uint32_t worker,std::uint32_t cmd,Ops& ops,Erase erase,Exit exit){
  ops.ReleaseVmValue(cmd,36u,36u);DestroyOriginalDisposalRing(worker+3208u,ops);
  RetireOriginalDisposalManagerState(worker,ops,erase);exit(worker);
}
template<class Ops> void StopOriginalDisposalWorker(std::uint32_t worker,std::uint32_t cmd,Ops& ops){
  StopOriginalDisposalWorkerWithServices(worker,cmd,ops,[&](auto tree,auto node){ops.CallOriginalDisposalTreeErase(tree,node);},[&](auto thread){ops.CallOriginalDisposalThreadExit(thread);});
}
// USA 8260E520. Lookup is the 825B6218 return value plus its stack out word.
// All other resource operations retain the original argument/ownership ABI.
// These services can mutate the command; reload source fields as PPC does.
template<class Ops,class Services,class Special> void LoadOriginalDisposalResourceCommandWithSpecial(std::uint32_t cmd,Ops& ops,Services& services,Special special){
  const auto owner=ops.ReadWord(cmd+4u);if(!owner)return;
  const OriginalDisposalResourceLookup lookup=services.CallOriginalDisposalResourceLookup(owner,ops.ReadWord(cmd+8u));
  ops.WriteWord(cmd+32u,lookup.resource);
  if(lookup.resource){if(!ops.ReadByte(cmd+24u))ops.WriteWord(cmd+32u,0u);}
  else if(lookup.existing_count){
    if(ops.ReadWord(cmd+4u)!=0x82e68584u){
      const auto object=ops.ReadWord(cmd+28u),parameter=ops.ReadWord(cmd+16u);
      ops.CallOriginalDisposalPrepare(ops.ReadWord(ops.ReadWord(object)+12u),object,parameter,0u);
      const auto count=ops.ReadWord(cmd+20u),request=ops.ReadWord(cmd+28u),current_owner=ops.ReadWord(cmd+4u);
      ops.WriteWord(cmd+32u,services.CallOriginalDisposalResourceLoad(current_owner,request,count));
    }else{
      const auto loaded=special(0x82e68584u,ops.ReadWord(cmd+28u));
      const auto request=ops.ReadWord(cmd+28u);ops.WriteWord(cmd+32u,loaded);
      if(request)DeleteOriginalDisposalResourceRequest(request,ops);
      ops.WriteWord(cmd+28u,0u);
    }
  }
  if(ops.ReadByte(cmd+24u))return;
  const auto resource=ops.ReadWord(cmd+32u);
  if(resource){const auto key=ops.ReadWord(cmd+8u),current_owner=ops.ReadWord(cmd+4u);services.CallOriginalDisposalResourcePublish(current_owner,resource,key);}
  ops.ReleaseVmValue(cmd,36u,36u);
}
template<class Ops,class Services> void LoadOriginalDisposalResourceCommandWithServices(std::uint32_t cmd,Ops& ops,Services& services){
  LoadOriginalDisposalResourceCommandWithSpecial(cmd,ops,services,[&](auto o,auto r){return ops.CallOriginalDisposalSpecialLoad(o,r);});
}
template<class Ops> void LoadOriginalDisposalResourceCommand(std::uint32_t cmd,Ops& ops){
  LoadOriginalDisposalResourceCommandWithServices(cmd,ops,ops);
}
// Complete eight-case dispatcher, conditional on actual callback services.
// Invalid opcode is explicitly reported to the host (original skips it).
// The guarded dequeue and enum are host composition, not source instructions.
template<class Ops> OriginalDisposalWorkerResult ExecuteOriginalDisposalCompleteCommand(std::uint32_t service,std::uint32_t cmd,Ops& ops){
  const auto opcode=ops.ReadWord(cmd);
  if(opcode==2u){StopOriginalDisposalWorker(service+4u,cmd,ops);return OriginalDisposalWorkerResult::Stop;}
  if(opcode==3u){LoadOriginalDisposalResourceCommand(cmd,ops);return OriginalDisposalWorkerResult::Continue;}
  if(ExecuteOriginalDisposalTicketCommand(service,cmd,ops)||ExecuteOriginalDisposalAdditionalCommand(service+4u,cmd,ops))return OriginalDisposalWorkerResult::Continue;
  return OriginalDisposalWorkerResult::Unhandled;
}
template<class Ops> OriginalDisposalWorkerResult ExecuteOriginalDisposalCompleteWorkerStep(std::uint32_t service,std::uint32_t scratch,Ops& ops){
  if(!DequeueOriginalDisposalRing(service+3212u,scratch,1u,ops))return OriginalDisposalWorkerResult::NoCommand;
  return ExecuteOriginalDisposalCompleteCommand(service,ops.ReadWord(scratch),ops);
}
} // namespace hulk::eor::source_fields
