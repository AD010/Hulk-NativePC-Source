#pragma once
#include "eor_original_effect_resource_loader.h"

namespace hulk::eor::source_fields {
// USA 825DC640. The producer holds manager+456 across list selection,
// header creation and node insertion. Header allocation must succeed
// if node allocation succeeds; original node OOM is not repaired.
template<class Ops> void QueueOriginalDeferredDisposal(std::uint32_t manager,std::uint32_t p,Ops& ops){
  ops.LockOriginalDisposal(manager+456u,0xffffffffu);
  const auto method=ops.ReadWord(ops.ReadWord(p)+8u);
  const auto field=manager+((ops.QueryOriginalDisposalClass(method,p)&255u)?452u:448u);
  if(!ops.ReadWord(field)){
    const auto list=ops.AllocateVmValue(8u,8u);
    if(list){ops.WriteWord(list,0u);ops.WriteByte(list+4u,0u);}
    ops.WriteWord(field,list);
  }
  QueueOriginalWorldActivation(ops.ReadWord(field),p,ops);
  ops.UnlockOriginalDisposal(manager+456u);
}
// USA 825E0438, specialized 12-byte commands825D2CC8/825D2CE0.
// Command-buffer growth825DDCF8 must provide sufficient live storage.
// Original command allocation consumes 12 bytes, not a pool block.
template<class Ops> void SubmitOriginalDeferredDisposal(std::uint32_t list,bool asynchronous,Ops& ops){
  constexpr std::uint32_t manager=0x82e68480u;
  auto cmd=ops.ReadWord(manager+180u);const auto end=ops.ReadWord(manager+184u);
  if(cmd+12u>end){ops.GrowOriginalDisposalCommands(manager,1u);cmd=ops.ReadWord(manager+180u);}
  ops.WriteWord(manager+180u,cmd+12u);ops.WriteWord(cmd,asynchronous?0x825d2ce0u:0x825d2cc8u);
  ops.WriteWord(cmd+4u,12u);ops.WriteWord(cmd+8u,list);
}
// USA 825DB1D0 (normal=false) and825DB230 (alternate=true).
// The alternate flush changes both ordering and execution mode of 448.
// Submission is synchronous; ownership passes to the command consumer.
template<class Ops> void FlushOriginalDeferredDisposals(std::uint32_t manager,bool alternate,Ops& ops){
  ops.LockOriginalDisposal(manager+456u,0xffffffffu);
  const auto flush=[&](std::uint32_t offset,bool async){if(const auto list=ops.ReadWord(manager+offset)){SubmitOriginalDeferredDisposal(list,async,ops);ops.WriteWord(manager+offset,0u);}};
  if(alternate){flush(452u,false);flush(448u,true);}else{flush(448u,false);flush(452u,false);}
  ops.UnlockOriginalDisposal(manager+456u);
}
// USA 825D2CC8/825D2CE0 ->82635CE0/82635CF0. Original dispatcher
// supplies the command identity. Unknown identities do not access data.
template<class Ops> bool ExecuteOriginalDeferredDisposalCommand(std::uint32_t method,std::uint32_t cmd,Ops& ops){
  if(method!=0x825d2cc8u&&method!=0x825d2ce0u)return false;
  const auto list=ops.ReadWord(cmd+8u),manager=ops.ReadWord(0x82e78710u);
  ops.WriteByte(list+4u,method==0x825d2ce0u?1u:0u);
  QueueOriginalWorldActivation(manager+948u,list,ops);return true;
}
// USA 826342B8. Replacing a pending async ticket releases the previous
// one; virtual56 transfers ownership of the new list to the service.
template<class Ops> void SubmitOriginalAsyncDisposal(std::uint32_t state,std::uint32_t list,Ops& ops){
  const auto old=ops.ReadWord(state+4u);
  if(old!=0xffffffffu){const auto service=ops.ReadWord(0x82e72ddcu);ops.CallOriginalDisposalTicketRelease(ops.ReadWord(ops.ReadWord(service)+64u),service,old);ops.WriteWord(state+4u,0xffffffffu);}
  const auto service=ops.ReadWord(0x82e72ddcu);
  const auto ticket=ops.CallOriginalDisposalTicketSubmit(ops.ReadWord(ops.ReadWord(service)+56u),service,list);
  ops.WriteWord(state+4u,ticket);ops.WriteWord(state,2u);
}
// USA 82634328. Poll low byte; completion releases a reloaded ticket.
// The actual asynchronous resource service is still an ABI boundary.
template<class Ops> void PollOriginalAsyncDisposal(std::uint32_t state,Ops& ops){
  const auto ticket=ops.ReadWord(state+4u);if(ticket==0xffffffffu)return;
  const auto service=ops.ReadWord(0x82e72ddcu);
  if(ops.CallOriginalDisposalTicketPoll(ops.ReadWord(ops.ReadWord(service)+60u),service,ticket)&255u){
    const auto current=ops.ReadWord(0x82e72ddcu),id=ops.ReadWord(state+4u);
    ops.CallOriginalDisposalTicketRelease(ops.ReadWord(ops.ReadWord(current)+64u),current,id);
    ops.WriteWord(state+4u,0xffffffffu);ops.WriteWord(state,3u);
  }else ops.WriteWord(state,2u);
}
// USA 826368C0. Render-side queue consumer. Synchronous lists invoke
// virtual4 on each object, then release list nodes and the 8-byte header.
// Asynchronous lists are transferred, not freed by this function.
// The outer queue is traversed after callbacks, then cleared in reverse.
template<class Ops,class Delete> void ConsumeOriginalDeferredDisposalsWithDelete(std::uint32_t manager,Ops& ops,Delete dispose){
  const auto outer=manager+948u;auto node=ops.ReadWord(outer);if(!node)return;
  for(;node;node=ops.ReadWord(node+8u)){
    const auto list=ops.ReadWord(node),async=ops.ReadByte(list+4u);
    ops.WriteByte(manager+960u,1u);
    if(async)SubmitOriginalAsyncDisposal(0x82e2d350u,list,ops);
    else{
      for(auto n=ops.ReadWord(list);n;){const auto p=ops.ReadWord(n),next=ops.ReadWord(n+8u);dispose(ops.ReadWord(ops.ReadWord(p)+4u),p);RemoveOriginalEmitterQueueNode(list,n,ops);n=next;}
      ClearOriginalEmitterQueue(list,ops);ops.ReleaseVmValue(list,8u,8u);
    }
    ops.WriteByte(manager+960u,0u);
  }
  ClearOriginalEmitterQueue(outer,ops);
}
template<class Ops> void ConsumeOriginalDeferredDisposals(std::uint32_t manager,Ops& ops){
  ConsumeOriginalDeferredDisposalsWithDelete(manager,ops,[&](auto method,auto p){ops.CallOriginalDisposalDelete(method,p);});
}
} // namespace hulk::eor::source_fields
