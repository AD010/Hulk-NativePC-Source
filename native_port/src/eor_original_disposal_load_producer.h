#pragma once
#include "eor_original_disposal_producers.h"

namespace hulk::eor::source_fields {
// USA 8260D7A0: unsigned key lower_bound in a sorted source word array.
// Live table has a nonnegative signed count and representable offsets.
template<class Ops> std::uint32_t FindOriginalDisposalSortedKey(std::uint32_t key,std::uint32_t words,std::uint32_t count,Ops& ops){
  if(!count)return 0xffffffffu;
  std::uint32_t lo=0u,hi=count-1u;
  while(lo<hi){const auto mid=lo+(hi-lo)/2u;if(ops.ReadWord(words+4u*mid)<key)lo=mid+1u;else hi=mid;}
  return ops.ReadWord(words+4u*lo)==key?lo:0xffffffffu;
}
// USA 8260E2A0 (manager virtual40). The caller has already established
// the pending request as appropriate. Do not reserve it a second time.
// Source requires successful allocation, enqueue and synchronous barrier.
// Special preparation8260E0D0 is a distinct service that may rewrite cmd+28.
// On the worker thread the source directly calls the ordinary load virtual,
// even for the special owner. Do not route this branch through the queue.
template<class Ops,class Queue,class Special> std::uint32_t InvokeOriginalDisposalLoadWithPreparation(std::uint32_t service,std::uint32_t owner,std::uint32_t key,std::uint32_t request,std::uint32_t prepare,std::uint32_t count,std::uint32_t blocking,Ops& ops,Queue enqueue,Special special){
  if(IsOriginalDisposalWorkerThread(service,ops)){
    ops.CallOriginalDisposalPrepare(ops.ReadWord(ops.ReadWord(request)+12u),request,prepare,0u);
    return LoadOriginalDisposalResource(owner,request,count,ops);
  }
  const auto cmd=ops.AllocateVmValue(36u,36u);
  ops.WriteWord(cmd+32u,0u);ops.WriteWord(cmd+8u,key);ops.WriteByte(cmd+24u,blocking&255u);
  ops.WriteWord(cmd+20u,count);ops.WriteWord(cmd+4u,owner);ops.WriteWord(cmd+28u,request);ops.WriteWord(cmd+16u,prepare);
  ops.WriteWord(cmd,3u);ops.WriteWord(cmd+12u,0xffffffffu);
  if(owner==0x82e68584u)special(service,owner,cmd);
  enqueue(service+3212u,cmd,1u);
  if(!(blocking&255u))return 0u;
  ops.CallOriginalDisposalBarrier(ops.ReadWord(ops.ReadWord(service)+28u),service);
  const auto result=ops.ReadWord(cmd+32u);ops.ReleaseVmValue(cmd,36u,36u);return result;
}
template<class Ops,class Queue> std::uint32_t InvokeOriginalDisposalLoadWithQueue(std::uint32_t service,std::uint32_t owner,std::uint32_t key,std::uint32_t request,std::uint32_t prepare,std::uint32_t count,std::uint32_t blocking,Ops& ops,Queue enqueue){
  return InvokeOriginalDisposalLoadWithPreparation(service,owner,key,request,prepare,count,blocking,ops,enqueue,[&](auto s,auto o,auto c){ops.CallOriginalDisposalSpecialPrepare(s,o,c);});
}
} // namespace hulk::eor::source_fields
