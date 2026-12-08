#pragma once
#include "eor_original_effect_disposal_composition.h"

namespace hulk::eor::source_fields {
// USA 8260D378. The original scans at most 257 candidates, wrapping
// the ticket to eight bits. Even if all are occupied it marks the last
// candidate; do not call with a full table in a live host. Lock services
// are synchronous and the ticket table belongs to the original manager.
template<class Ops> std::uint32_t ReserveOriginalDisposalTicket(std::uint32_t service,Ops& ops){
  ops.LockOriginalDisposalTicket(service+3184u,0xffffffffu);
  auto counter=ops.ReadWord(service+3160u);std::uint32_t ticket=0u;
  for(std::uint32_t attempt=0;;++attempt){
    ticket=counter&255u;ops.WriteWord(service+3160u,++counter);
    if(!ops.ReadByte(service+92u+12u*ticket)||attempt>=256u)break;
  }
  ops.WriteByte(service+92u+12u*ticket,1u);
  ops.UnlockOriginalDisposalTicket(service+3184u);return ticket;
}
// USA 8260D568, slot56 of 82068FE8. Mandatory 36/36 allocation.
// The original only clears the specified fields; queue826DD2A8 is an
// explicit transport boundary. The list belongs to the worker after submit.
template<class Ops,class Queue> std::uint32_t SubmitOriginalDisposalTicketWithQueue(std::uint32_t service,std::uint32_t list,Ops& ops,Queue enqueue){
  const auto cmd=ops.AllocateVmValue(36u,36u);
  ops.WriteWord(cmd,7u);ops.WriteWord(cmd+8u,0u);
  const auto ticket=ReserveOriginalDisposalTicket(service,ops);
  ops.WriteWord(cmd+12u,ticket);ops.WriteWord(service+96u+12u*ticket,0u);
  ops.WriteWord(cmd+4u,0u);ops.WriteByte(cmd+24u,0u);ops.WriteWord(cmd+28u,list);
  enqueue(service+3212u,cmd,1u);return ticket;
}
template<class Ops> std::uint32_t SubmitOriginalDisposalTicketNative(std::uint32_t service,std::uint32_t list,Ops& ops){
  return SubmitOriginalDisposalTicketWithQueue(service,list,ops,[&](auto queue,auto cmd,auto blocking){ops.EnqueueOriginalDisposalTicketCommand(queue,cmd,blocking);});
}
// USA 8260D758 and 8260D740 (slots60 and64). Poll reads service+96.
// The worker receives the secondary thread subobject service+4, so its
// +92 word is the same status. Occupancy is a separate byte at service+92.
template<class Ops> bool PollOriginalDisposalTicketNative(std::uint32_t service,std::uint32_t ticket,Ops& ops){
  return ops.ReadWord(service+96u+12u*ticket)==2u;
}
template<class Ops> void ReleaseOriginalDisposalTicketNative(std::uint32_t service,std::uint32_t ticket,Ops& ops){
  ops.WriteByte(service+92u+12u*ticket,0u);
}
// USA worker8260E3B8, opcode7 body8260E6C4..8260E74C. Entry is
// after command dequeue and switch selection, before common worker tail.
// List must be live and owned by this command. The original preserves
// the command if byte24 is nonzero; neither path frees the ticket table.
// Unknown object virtuals retain the caller's actual dispatch contract.
// worker is the secondary thread this, not the complete manager.
template<class Ops,class Delete> void ExecuteOriginalDisposalTicketBody(std::uint32_t worker,std::uint32_t cmd,Ops& ops,Delete dispose){
  const auto entry=worker+12u*ops.ReadWord(cmd+12u);
  ops.WriteWord(entry+92u,1u);
  const auto list=ops.ReadWord(cmd+28u);
  for(auto n=ops.ReadWord(list);n;){
    const auto object=ops.ReadWord(n),next=ops.ReadWord(n+8u);
    dispose(ops.ReadWord(ops.ReadWord(object)+4u),object);
    RemoveOriginalEmitterQueueNode(list,n,ops);n=next;
  }
  ClearOriginalEmitterQueue(list,ops);ops.ReleaseVmValue(list,8u,8u);
  if(!ops.ReadByte(cmd+24u))ops.ReleaseVmValue(cmd,36u,36u);
  ops.WriteWord(entry+92u,2u);
}
template<class Ops> bool ExecuteOriginalDisposalTicketCommand(std::uint32_t service,std::uint32_t cmd,Ops& ops){
  if(ops.ReadWord(cmd)!=7u)return false;
  ExecuteOriginalDisposalTicketBody(service+4u,cmd,ops,[&](auto method,auto object){DeleteOriginalEffectDisposalObject(method,object,ops);});return true;
}
} // namespace hulk::eor::source_fields
