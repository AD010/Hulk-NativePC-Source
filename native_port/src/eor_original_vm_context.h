#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 825EA140: method execution may return a result without a callback.
inline constexpr bool OriginalVmMethodCallbackAllowed(std::uint32_t owner_flags) noexcept {
  return !(owner_flags&0x00040000u);
}
// USA 826C383C..826C388C and 826C3760..826C37A8. The list's
// first node stores the tail in +4; other nodes store predecessors.
// Source-address witness for valid lists; allocation is a boundary.
template<class Ops> void AppendOriginalVmFrame(std::uint32_t list,
    std::uint32_t frame,Ops& ops) {
  const auto node=ops.AllocateFrameNode(12u,12u);
  if(!node)return;
  ops.WriteWord(node,frame);
  ops.WriteWord(node+8u,0u);
  const auto head=ops.ReadWord(list);
  if(head) {
    const auto tail=ops.ReadWord(head+4u);
    ops.WriteWord(head+4u,node);
    ops.WriteWord(node+4u,tail);
    ops.WriteWord(tail+8u,node);
  } else {
    ops.WriteWord(node+4u,node);
    ops.WriteWord(list,node);
  }
}
template<class Ops> void EraseOriginalVmFrame(std::uint32_t list,
    std::uint32_t node,Ops& ops) {
  const auto next=ops.ReadWord(node+8u),prev=ops.ReadWord(node+4u);
  if(next)ops.WriteWord(next+4u,prev);
  else ops.WriteWord(ops.ReadWord(list)+4u,prev);
  if(ops.ReadWord(list)==node)ops.WriteWord(list,next);
  else ops.WriteWord(prev+8u,next);
  ops.ReleaseFrameNode(node,12u,12u);
}
// USA 825EC864..825EC8D0. Pop the newest frame and restore the
// previous frame, not the just-finished scratch address. The count and
// linked list must agree; the original has no safe empty-list fallback.
template<class Ops> void PopOriginalVmFrame(std::uint32_t vm,Ops& ops) {
  if(!ops.ReadWord(vm+11448u))return;
  const auto list=vm+11444u;
  const auto head=ops.ReadWord(list);
  EraseOriginalVmFrame(list,head?ops.ReadWord(head+4u):0u,ops);
  const auto count=ops.ReadWord(vm+11448u)-1u;
  ops.WriteWord(vm+11448u,count);
  std::uint32_t current=0u;
  if(count) {
    const auto remaining=ops.ReadWord(list);
    current=ops.ReadWord(remaining?ops.ReadWord(remaining+4u):0u);
  }
  ops.WriteWord(vm,current);
}
// USA 825EABA4..825EABFC: source singleton publication, NOT a
// thread-safe native singleton. Initialization and exit registration
// remain original ABI boundaries.
template<class Ops,class Initialize> std::uint32_t AcquireOriginalEventInterpreterWithInitializer(Ops& ops,Initialize&& initialize) {
  constexpr std::uint32_t published=0x82e68628u,vm=0x82e68630u;
  constexpr std::uint32_t guard=0x82e6b31cu,mark=0x82e6b318u;
  if(const auto existing=ops.ReadWord(published))return existing;
  const auto flags=ops.ReadWord(guard);
  ops.WriteByte(mark,1u);
  if(!(flags&1u)) {
    ops.WriteWord(guard,flags|1u);
    initialize(vm);
    ops.RegisterInterpreterShutdown(0x82cc02a8u);
  }
  ops.WriteWord(published,vm);
  return vm;
}
template<class Ops> std::uint32_t AcquireOriginalEventInterpreter(Ops& ops) {
  return AcquireOriginalEventInterpreterWithInitializer(ops,[&](std::uint32_t vm){ops.InitializeInterpreter(vm);});
}
// USA 825EA07C..825EA1AC (825EA1B8 tail thunk). The method callback
// and typed result factory remain original ABI boundaries. A valid
// method/event, bounded context stack, successful list allocation and
// live scratch storage are caller preconditions. No live native ABI.
template<class Ops> std::uint32_t ExecuteOriginalVmMethodWitness(
    std::uint32_t vm,std::uint32_t method,std::uint32_t event,
    std::uint32_t scratch,Ops& ops) {
  const auto tag=ops.ReadByte(method+8u)&255u;
  if(tag==122u) {
    const auto result=ops.ReadWord(vm+11460u);
    ops.WriteWord(scratch+84u,result);
    ops.WriteWord(result+4u,ops.ReadWord(result+4u)+1u);
  } else {
    const auto index=tag<128u?tag:tag|0xffffff00u;
    const auto entry=ops.ReadWord(0x82ed2038u+4u*index);
    ops.WriteWord(scratch+84u,ops.CallVmResultFactory(ops.ReadWord(entry),vm,method,event));
  }
  const auto data=ops.ReadWord(method+4u);
  ops.WriteWord(scratch+80u,event);
  ops.WriteWord(scratch+88u,data);
  ops.WriteByte(scratch+96u,0u);
  ops.WriteByte(scratch+97u,0u);
  AppendOriginalVmFrame(vm+11444u,scratch+80u,ops);
  const auto previous=ops.ReadWord(vm+32u);
  const auto depth=ops.ReadWord(vm+11448u)+1u;
  ops.WriteWord(vm,scratch+80u);
  ops.WriteWord(vm+11448u,depth);
  const auto owner=ops.ReadWord(event+20u);
  if(ops.ReadWord(vm+4u*(previous+2093u))!=owner) {
    ops.WriteWord(vm+32u,previous+1u);
    ops.WriteWord(vm+4u*(previous+1u+2093u),owner);
  }
  if(OriginalVmMethodCallbackAllowed(ops.ReadWord(ops.ReadWord(event+20u)+16u)))
    ops.CallVmMethod(ops.ReadWord(method),vm);
  PopOriginalVmFrame(vm,ops);
  // Both callback and suppressed-callback paths restore the prior frame.
  // The separate owner stack is unwound only above the saved depth.
  while(static_cast<std::int32_t>(ops.ReadWord(vm+32u))>static_cast<std::int32_t>(previous)) {
    const auto top=ops.ReadWord(vm+32u);
    ops.WriteWord(vm+4u*(top+2093u),0u);
    ops.WriteWord(vm+32u,ops.ReadWord(vm+32u)-1u);
  }
  if(!ops.ReadWord(vm+11448u) && ops.ReadByte(vm+5u))ops.WriteByte(vm+5u,0u);
  return ops.ReadWord(scratch+84u);
}
} // namespace hulk::eor::source_fields
