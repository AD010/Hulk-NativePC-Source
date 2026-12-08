#pragma once
#include "eor_original_disposal_startup.h"

namespace hulk::eor::source_fields {
// USA 826CD690. Check actual thread identity, not the running flag.
template<class Ops> bool IsOriginalDisposalWorkerThread(std::uint32_t service,Ops& ops){
  const auto id=ops.CallOriginalThreadCurrentId();return id==ops.ReadWord(service+12u);
}
// USA 8260D4F0. Source requires a successful allocation and queue admission.
template<class Ops,class Queue> std::uint32_t SubmitOriginalResourceReleaseWithQueue(std::uint32_t service,std::uint32_t pointer,Ops& ops,Queue enqueue){
  const auto cmd=ops.AllocateVmValue(36u,36u);ops.WriteWord(cmd,6u);ops.WriteWord(cmd+8u,0u);
  const auto ticket=ReserveOriginalDisposalTicket(service,ops);ops.WriteWord(cmd+12u,ticket);ops.WriteWord(service+96u+12u*ticket,0u);
  ops.WriteWord(cmd+4u,0u);ops.WriteByte(cmd+24u,0u);ops.WriteWord(cmd+32u,pointer);enqueue(service+3212u,cmd,1u);return ticket;
}
// USA 8260D5E0. Argument order is source ABI r4,r5,r6,r7.
template<class Ops,class Queue> std::uint32_t SubmitOriginalDisposalInvokeWithQueue(std::uint32_t service,std::uint32_t object,std::uint32_t argument,std::uint32_t prepare,std::uint32_t value,Ops& ops,Queue enqueue){
  const auto cmd=ops.AllocateVmValue(36u,36u);ops.WriteWord(cmd,5u);ops.WriteWord(cmd+8u,0u);
  const auto ticket=ReserveOriginalDisposalTicket(service,ops);ops.WriteWord(cmd+12u,ticket);ops.WriteWord(service+96u+12u*ticket,0u);
  ops.WriteWord(cmd+4u,0u);ops.WriteByte(cmd+24u,0u);ops.WriteWord(cmd+20u,value);ops.WriteWord(cmd+32u,argument);ops.WriteWord(cmd+28u,object);ops.WriteWord(cmd+16u,prepare);enqueue(service+3212u,cmd,1u);return ticket;
}
// USA 8260D3F8. The synchronous barrier is the actual manager virtual28;
// it must finish this retained command before return. Never emulate by a sleep.
template<class Ops,class Queue> std::uint32_t InvokeOriginalDisposalWithQueue(std::uint32_t service,std::uint32_t object,std::uint32_t argument,std::uint32_t prepare,std::uint32_t value,Ops& ops,Queue enqueue){
  if(IsOriginalDisposalWorkerThread(service,ops)){
    ops.CallOriginalDisposalPrepare(ops.ReadWord(ops.ReadWord(object)+12u),object,prepare,0u);
    return ops.CallOriginalDisposalExecute(ops.ReadWord(ops.ReadWord(object)+4u),object,argument,value);
  }
  const auto cmd=ops.AllocateVmValue(36u,36u);ops.WriteWord(cmd+20u,value);ops.WriteWord(cmd+8u,0u);ops.WriteByte(cmd+24u,1u);ops.WriteWord(cmd+4u,0u);ops.WriteWord(cmd+32u,argument);ops.WriteWord(cmd+28u,object);ops.WriteWord(cmd+16u,prepare);ops.WriteWord(cmd+12u,0xffffffffu);ops.WriteWord(cmd,4u);
  enqueue(service+3212u,cmd,1u);ops.CallOriginalDisposalBarrier(ops.ReadWord(ops.ReadWord(service)+28u),service);
  const auto result=ops.ReadWord(cmd+20u);ops.ReleaseVmValue(cmd,36u,36u);return result;
}
// USA 8260D670. The low byte of blocking controls retention, but the entire
// byte is stored. On the worker thread the function runs immediately.
template<class Ops,class Queue> std::uint32_t InvokeOriginalDisposalFunctionWithQueue(std::uint32_t service,std::uint32_t function,std::uint32_t argument,std::uint32_t blocking,Ops& ops,Queue enqueue){
  if(IsOriginalDisposalWorkerThread(service,ops))return ops.CallOriginalDisposalFunction(function,argument);
  const auto cmd=ops.AllocateVmValue(36u,36u);ops.WriteWord(cmd+8u,0u);ops.WriteWord(cmd,8u);ops.WriteWord(cmd+4u,0u);ops.WriteWord(cmd+28u,function);ops.WriteWord(cmd+16u,0u);ops.WriteWord(cmd+20u,0u);ops.WriteByte(cmd+24u,blocking&255u);ops.WriteWord(cmd+32u,argument);ops.WriteWord(cmd+12u,0xffffffffu);
  enqueue(service+3212u,cmd,1u);if(!(blocking&255u))return 0u;
  ops.CallOriginalDisposalBarrier(ops.ReadWord(ops.ReadWord(service)+28u),service);
  const auto result=ops.ReadWord(cmd+20u);ops.ReleaseVmValue(cmd,36u,36u);return result;
}
// USA 8260D778: occupancy, not completion, gates the result read.
template<class Ops> std::uint32_t ReadOriginalDisposalTicketResult(std::uint32_t service,std::uint32_t ticket,Ops& ops){
  const auto entry=service+12u*ticket;return ops.ReadByte(entry+92u)?ops.ReadWord(entry+88u):0u;
}
// USA 8260D800: only opcode initialized. Return means enqueued, not stopped.
template<class Ops,class Queue> void RequestOriginalDisposalStopWithQueue(std::uint32_t service,Ops& ops,Queue enqueue){
  const auto cmd=ops.AllocateVmValue(36u,36u);ops.WriteWord(cmd,2u);enqueue(service+3212u,cmd,1u);
}
// USA 8260DA80, slot28. scratch is an exclusive, live 8-byte source
// address corresponding to the stack semaphore. The original ignores create,
// enqueue and wait results; successful services are a live precondition.
// The wait must not return before the worker has consumed the barrier command.
template<class Ops,class Queue> void BarrierOriginalDisposalWithQueue(std::uint32_t service,std::uint32_t scratch,Ops& ops,Queue enqueue){
  if(IsOriginalDisposalWorkerThread(service,ops))return;
  ops.WriteWord(scratch,0u);ops.WriteWord(scratch+4u,0u);
  (void)CreateOriginalDisposalSemaphore(scratch,1u,0u,ops);
  const auto cmd=ops.AllocateVmValue(36u,36u);ops.WriteWord(cmd,1u);ops.WriteWord(cmd+32u,scratch);enqueue(service+3212u,cmd,1u);
  (void)WaitOriginalDisposalSemaphore(scratch,0xffffffffu,ops);CloseOriginalDisposalSemaphore(scratch,ops);
  // 826DD0D0 destructor closes only if the handle remains nonzero.
  if(const auto handle=ops.ReadWord(scratch)){ops.CallOriginalDisposalCloseHandle(handle);ops.WriteWord(scratch,0u);}
}
template<class Ops> auto OriginalDisposalProducerQueue(Ops& ops){return [&](std::uint32_t q,std::uint32_t c,std::uint32_t b){(void)EnqueueOriginalDisposalRing(q,c,b,ops);};}
} // namespace hulk::eor::source_fields
