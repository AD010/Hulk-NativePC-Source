#pragma once
#include "eor_original_async_disposal_transport.h"

namespace hulk::eor::source_fields {
// USA 8260E4F0: complete the ticket before releasing a nonretained command.
template<class Ops,class Resolve,class Release> void ExecuteOriginalDisposalResolveCommand(std::uint32_t worker,std::uint32_t cmd,Ops& ops,Resolve resolve,Release release){
  const auto entry=worker+12u*ops.ReadWord(cmd+12u);
  ops.WriteWord(entry+92u,1u);
  const auto pointer=ops.ReadWord(cmd+32u);
  const auto resolved=resolve(pointer,0x82e7c9c0u);
  if(resolved)release(resolved);
  ops.WriteWord(entry+92u,2u);
  if(!ops.ReadByte(cmd+24u))ops.ReleaseVmValue(cmd,36u,36u);
}
// Reusable source bodies; native transports can select these without
// instantiating unrelated semaphore or resolver callbacks.
template<class Ops> void ExecuteOriginalDisposalInvokeCommand(std::uint32_t worker,std::uint32_t cmd,std::uint32_t opcode,Ops& ops){
    std::uint32_t ticket=0u;
    if(opcode==5u){ticket=ops.ReadWord(cmd+12u);ops.WriteWord(worker+92u+12u*ticket,1u);}
    const auto object=ops.ReadWord(cmd+28u);
    const auto parameter=ops.ReadWord(cmd+16u);
    const auto prepare=ops.ReadWord(ops.ReadWord(object)+12u);
    ops.CallOriginalDisposalPrepare(prepare,object,parameter,0u);
    const auto target=ops.ReadWord(cmd+28u);
    const auto arg2=ops.ReadWord(cmd+20u),arg1=ops.ReadWord(cmd+32u);
    const auto execute=ops.ReadWord(ops.ReadWord(target)+4u);
    const auto result=ops.CallOriginalDisposalExecute(execute,target,arg1,arg2);
    ops.WriteWord(cmd+20u,result);
    if(opcode==5u)ops.WriteWord(worker+84u+12u*ticket,result);
    if(!ops.ReadByte(cmd+24u))ops.ReleaseVmValue(cmd,36u,36u);
    if(opcode==5u)ops.WriteWord(worker+92u+12u*ticket,2u);
}
template<class Ops> void ExecuteOriginalDisposalFunctionCommand(std::uint32_t cmd,Ops& ops){
    const auto argument=ops.ReadWord(cmd+32u),function=ops.ReadWord(cmd+28u);
    const auto result=ops.CallOriginalDisposalFunction(function,argument);
    ops.WriteWord(cmd+20u,result);
    if(!ops.ReadByte(cmd+24u))ops.ReleaseVmValue(cmd,36u,36u);
}
// USA 8260E3B8 switch table 82068F40. Recover cases 1,4,5,6,8;
// case7 remains the existing exact body. Callbacks are synchronous source
// ABI boundaries, not replacements for unresolved virtual/resource methods.
// worker is the secondary thread object (complete manager +4).
template<class Ops> bool ExecuteOriginalDisposalAdditionalCommand(std::uint32_t worker,std::uint32_t cmd,Ops& ops){
  const auto opcode=ops.ReadWord(cmd);
  if(opcode==1u){ // 8260E4D0: snapshot semaphore before command release
    const auto semaphore=ops.ReadWord(cmd+32u);
    ops.ReleaseVmValue(cmd,36u,36u);
    (void)SignalOriginalDisposalSemaphore(semaphore,ops);
    return true;
  }
  if(opcode==4u||opcode==5u){ExecuteOriginalDisposalInvokeCommand(worker,cmd,opcode,ops);return true;}
  if(opcode==6u){
    ExecuteOriginalDisposalResolveCommand(worker,cmd,ops,[&](auto pointer,auto type){return ops.CallOriginalDisposalResolve(pointer,type);},[&](auto resource){ops.CallOriginalDisposalResolved(resource);});
    return true;
  }
  if(opcode==8u){ExecuteOriginalDisposalFunctionCommand(cmd,ops);return true;}
  return false;
}
// Source ring + recovered cases; explicit caller owns cases 2/3 and unknown
// opcodes. Existing opcode7-only step is kept for compatibility.
template<class Ops,class Unknown> bool ExecuteOriginalDisposalExpandedWorkerStep(std::uint32_t service,std::uint32_t scratch,Ops& ops,Unknown unknown){
  return ExecuteOriginalDisposalWorkerStep(service,scratch,ops,[&](auto worker,auto cmd){
    if(!ExecuteOriginalDisposalAdditionalCommand(worker,cmd,ops))unknown(worker,cmd);
  });
}
} // namespace hulk::eor::source_fields
