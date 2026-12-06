#pragma once
#include <cstdint>
#include "eor_original_vm_string_storage.h"

namespace hulk::eor::source_fields {
// USA 8273D250: unsigned bytes, fold ASCII A-Z only. The original
// returns the raw difference if the right byte is NUL.
template<class Ops> std::int32_t CompareOriginalVmAscii(std::uint32_t left,
    std::uint32_t right,Ops& ops) {
  const auto fold=[](std::uint32_t c){return c>=65u && c<=90u?c|32u:c;};
  for(;;) {
    const auto b=ops.ReadByte(right++),a=ops.ReadByte(left++);
    if(!b)return static_cast<std::int32_t>(a);
    if(a==b)continue;
    const auto delta=static_cast<std::int32_t>(fold(a))-static_cast<std::int32_t>(fold(b));
    if(delta)return delta;
  }
}
// USA 829E422C is a tail thunk to 821B21B8. Save the next node
// before dispatching slot +8; a callback may unlink the current node.
// As in the original, the saved successor must remain valid.
template<class Ops> void NotifyOriginalVmValue(std::uint32_t value,Ops& ops) {
  auto node=ops.ReadWord(value+8u);
  while(node) {
    const auto vtable=ops.ReadWord(node);
    const auto next=ops.ReadWord(node+4u);
    const auto method=ops.ReadWord(vtable+8u);
    ops.CallVmValueObserver(method,node,value);
    node=next;
  }
}
// USA 826B36E8. Both successful parses notify even for an unchanged
// byte. Unrecognized input leaves both storage and observers untouched.
template<class Ops> bool ParseOriginalVmByteValue(std::uint32_t value,
    std::uint32_t text,Ops& ops) {
  std::uint32_t result=0u;
  if(!CompareOriginalVmAscii(text,0x82000654u,ops))result=1u;
  else if(CompareOriginalVmAscii(text,0x820474f4u,ops))return false;
  ops.WriteByte(value+12u,result);
  NotifyOriginalVmValue(value,ops);
  return true;
}
// USA 826B3768. Compare virtual type tokens (low byte) in right-then-
// left order. Payload is read only when both type tokens match.
template<class Ops> bool EqualOriginalVmByteValue(std::uint32_t left,
    std::uint32_t right,Ops& ops) {
  const auto b=ops.CallVmType(ops.ReadWord(ops.ReadWord(right)+44u),right)&255u;
  const auto a=ops.CallVmType(ops.ReadWord(ops.ReadWord(left)+44u),left)&255u;
  return a==b && ops.ReadByte(right+12u)==ops.ReadByte(left+12u);
}
// USA 826D56D0, 826C1870 tail thunk to 826C1168, 826B2018.
// Decrement the original class counter before retiring the string.
template<class Ops> void DestroyOriginalVmStringValue(std::uint32_t value,Ops& ops) {
  ops.WriteWord(value,0x820272b8u);
  ops.WriteWord(0x82ed3614u,ops.ReadWord(0x82ed3614u)-1u);
  ClearOriginalVmStringStorage(value+12u,ops);
  ops.WriteWord(value,0x82001288u);
}
// USA 82373350 deleting destructor, optional (16,16) release.
template<class Ops> std::uint32_t DeleteOriginalVmStringValue(std::uint32_t value,
    std::uint32_t flags,Ops& ops) {
  DestroyOriginalVmStringValue(value,ops);
  if(flags&1u)ops.ReleaseVmValue(value,16u,16u);
  return value;
}
// USA 826BA128 tail-calls 826B9FA0 with manager 82ED2CC8.
// The lower arena/free and synchronization calls retain original ABI.
// A non-tagged token must identify a live 12-byte allocation descriptor.
template<class Ops> void ReleaseOriginalVmHeapToken(std::uint32_t manager,
    std::uint32_t token,Ops& ops) {
  if(!token)return;
  if(token&1u) {
    ops.ReleaseVmRawAllocation(token&~1u);
    return;
  }
  if(ops.ReadByte(0x82ed2ac0u))ops.LockVmHeap(manager+44u,0xffffffffu);
  ops.ReleaseVmArenaAllocation(manager+4u,ops.ReadWord(token));
  ops.WriteHalf(token+8u,0u);
  ops.WriteWord(token,ops.ReadWord(manager+196u));
  ops.WriteWord(manager+196u,token);
  ops.WriteWord(manager+228u,ops.ReadWord(manager+228u)-1u);
  if(ops.ReadByte(0x82ed2ac0u))ops.UnlockVmHeap(manager+44u);
}
} // namespace hulk::eor::source_fields
