#pragma once
#include "eor_original_async_disposal_worker.h"

namespace hulk::eor::source_fields {
// USA 826DCFB8. Underlying kernel wait824C7250 is explicit. Original
// zero/0x80 succeed, 0x102 times out, other statuses retry (incl.0xC0).
// A backend must eventually return a terminating status; no fake wakeup.
template<class Ops> bool WaitOriginalDisposalSemaphore(std::uint32_t semaphore,std::uint32_t timeout,Ops& ops){
  for(;;){const auto status=ops.CallOriginalDisposalSemaphoreWait(ops.ReadWord(semaphore),timeout,1u);
    if(status==0u||status==128u)return true;
    if(status==258u)return false;
  }
}
// USA 826DD030. The ring callers discard the Boolean signal result.
template<class Ops> bool SignalOriginalDisposalSemaphore(std::uint32_t semaphore,Ops& ops){
  return ops.CallOriginalDisposalSemaphoreSignal(ops.ReadWord(semaphore),1u,0u)==1u;
}
// USA 826DD2A8/826DD408. Original ring fields: write+16,read+20,
// capacity+24,count+28,storage+32,lock+40; positive signed capacity,
// valid indices, nonoverlapping storage and real semaphore admission
// required. Do not substitute unchecked occupancy-based admission.
// The blocking parameter is the low byte of the original argument.
template<class Ops> bool EnqueueOriginalDisposalRing(std::uint32_t queue,std::uint32_t value,std::uint32_t blocking,Ops& ops){
  if(!WaitOriginalDisposalSemaphore(queue,(blocking&255u)?0xffffffffu:0u,ops))return false;
  ops.LockOriginalDisposalTicket(queue+40u,0xffffffffu);
  const auto index=ops.ReadWord(queue+16u),storage=ops.ReadWord(queue+32u);
  ops.WriteWord(storage+4u*index,value);
  const auto next=ops.ReadWord(queue+16u)+1u,capacity=ops.ReadWord(queue+24u),count=ops.ReadWord(queue+28u);
  ops.WriteWord(queue+16u,next%capacity);ops.WriteWord(queue+28u,count+1u);
  ops.UnlockOriginalDisposalTicket(queue+40u);(void)SignalOriginalDisposalSemaphore(queue+8u,ops);return true;
}
template<class Ops> bool DequeueOriginalDisposalRing(std::uint32_t queue,std::uint32_t out,std::uint32_t blocking,Ops& ops){
  if(!WaitOriginalDisposalSemaphore(queue+8u,(blocking&255u)?0xffffffffu:0u,ops))return false;
  ops.LockOriginalDisposalTicket(queue+40u,0xffffffffu);
  if(out){const auto index=ops.ReadWord(queue+20u),storage=ops.ReadWord(queue+32u);ops.WriteWord(out,ops.ReadWord(storage+4u*index));}
  const auto next=ops.ReadWord(queue+20u)+1u,capacity=ops.ReadWord(queue+24u),count=ops.ReadWord(queue+28u);
  ops.WriteWord(queue+20u,next%capacity);ops.WriteWord(queue+28u,count-1u);
  ops.UnlockOriginalDisposalTicket(queue+40u);(void)SignalOriginalDisposalSemaphore(queue,ops);return true;
}
// Complete manager pointer, not worker's secondary this. Both source
// paths address the same ring (manager+3212 == worker+3208).
// The original submit ignores the enqueue result; preserve that behavior.
// The step is a guarded host-side composition, not a claim to reconstruct
// the full 8-opcode blocking thread loop. On dequeue failure do not read
// an uninitialized command. Unknown opcodes must be handled by the caller.
template<class Ops> std::uint32_t SubmitOriginalDisposalTicketWithRing(std::uint32_t service,std::uint32_t list,Ops& ops){
  return SubmitOriginalDisposalTicketWithQueue(service,list,ops,[&](auto queue,auto cmd,auto blocking){(void)EnqueueOriginalDisposalRing(queue,cmd,blocking,ops);});
}
template<class Ops,class Unknown> bool ExecuteOriginalDisposalWorkerStep(std::uint32_t service,std::uint32_t scratch,Ops& ops,Unknown unknown){
  if(!DequeueOriginalDisposalRing(service+3212u,scratch,1u,ops))return false;
  const auto cmd=ops.ReadWord(scratch);
  if(!ExecuteOriginalDisposalTicketCommand(service,cmd,ops))unknown(service+4u,cmd);
  // Source common worker tail826CD5C8 is a literal blr.
  return true;
}
} // namespace hulk::eor::source_fields
