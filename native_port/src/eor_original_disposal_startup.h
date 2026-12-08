#pragma once
#include "eor_original_disposal_thread_services.h"

namespace hulk::eor::source_fields {
// USA 826DCF10. A failed create leaves both source words untouched.
template<class Ops> bool CreateOriginalDisposalSemaphore(std::uint32_t slot,std::uint32_t maximum,std::uint32_t initial,Ops& ops){
  const auto handle=ops.CallOriginalDisposalCreateSemaphore(0u,initial==0xffffffffu?maximum:initial,maximum,0u);
  if(!handle)return false;
  ops.WriteWord(slot,handle);ops.WriteWord(slot+4u,maximum);return true;
}
// USA 826DD160. Both semaphore creations happen even on allocation failure.
// Failure releases only owned storage and successfully created handles;
// capacity/cursors and the stale storage word are preserved as in PPC.
// The caller must not use a failed ring or initialize an already live ring.
template<class Ops> bool InitializeOriginalDisposalRing(std::uint32_t queue,std::uint32_t capacity,std::uint32_t storage,Ops& ops){
  if(storage){ops.WriteWord(queue+32u,storage);ops.WriteByte(queue+36u,0u);}
  else{ops.WriteWord(queue+32u,ops.CallOriginalDisposalTaggedAllocate(capacity*4u));ops.WriteByte(queue+36u,1u);}
  const bool writable=CreateOriginalDisposalSemaphore(queue,capacity,capacity,ops);
  const bool readable=CreateOriginalDisposalSemaphore(queue+8u,capacity,0u,ops);
  const auto buffer=ops.ReadWord(queue+32u);
  if(buffer&&writable&&readable){ops.WriteWord(queue+28u,0u);ops.WriteWord(queue+20u,0u);ops.WriteWord(queue+16u,0u);ops.WriteWord(queue+24u,capacity);return true;}
  if(ops.ReadByte(queue+36u)){ops.CallOriginalDisposalTaggedFree(buffer);ops.WriteByte(queue+36u,0u);}
  if(writable)CloseOriginalDisposalSemaphore(queue,ops);
  if(readable)CloseOriginalDisposalSemaphore(queue+8u,ops);
  return false;
}
// USA 826CD578: this operation is a real wait, unlike 826CD8D8.
// Do not invoke on the worker itself. The original ignores wait result.
template<class Ops> void JoinOriginalThread(std::uint32_t worker,Ops& ops){
  if(const auto handle=ops.ReadWord(worker+4u)){
    ops.CallOriginalThreadWait(handle,0xffffffffu);
    ops.CallOriginalDisposalCloseHandle(ops.ReadWord(worker+4u));ops.WriteWord(worker+4u,0u);
  }
}
// USA 8260D850. Source behavior deliberately does not guard failed ring
// or thread creation. Native caller must establish successful services
// before using this exact path. Naming and kernel services remain explicit.
template<class Ops> void StartOriginalDisposalService(std::uint32_t service,Ops& ops){
  (void)InitializeOriginalDisposalRing(service+3212u,64u,0u,ops);
  ops.CallOriginalThreadName(service+28u,0x82068fb0u);
  const auto worker=service+4u;
  (void)StartOriginalThread(worker,3u,32768u,ops);
  ops.CallOriginalThreadPostStart(ops.ReadWord(worker+4u));
  ops.WriteByte(service+84u,1u);
}
} // namespace hulk::eor::source_fields
