#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 825B953C..825B95C4 and 825B95F4..825B9674. The original
// state-specific symbol is bitwise XNOR, not XOR. The event overload
// reloads its symbol after failed lookups; the scalar overload does not.
// The class virtual, resource lookup and class table lookup are explicit
// original ABI boundaries. Addresses are source tokens, not host pointers.
template<class Ops,class Symbol> std::uint32_t FindOriginalEventMethodImpl(
    std::uint32_t owner,Symbol symbol,Ops& ops) {
  if(const auto resource=ops.ReadWord(owner+124u)) {
    if(ops.ReadWord(resource+24u)) {
      const auto current=ops.ReadWord(owner+124u);
      const auto key=~(ops.ReadWord(current+24u)^symbol());
      if(const auto method=ops.FindResourceMethod(current,key))return method+12u;
    }
    const auto key=symbol();
    const auto current=ops.ReadWord(owner+124u);
    if(const auto method=ops.FindResourceMethod(current,key))return method+12u;
  }
  const auto vtable=ops.ReadWord(owner);
  const auto key=symbol();
  const auto descriptor=ops.CallEventClassVirtual(ops.ReadWord(vtable+8u),owner);
  const auto entry=ops.FindClassMethod(ops.ReadWord(descriptor+40u),key);
  return entry?entry+12u:0u;
}
template<class Ops> std::uint32_t FindOriginalEventMethod(std::uint32_t owner,
    std::uint32_t event,Ops& ops) {
  return FindOriginalEventMethodImpl(owner,[&]{return ops.ReadWord(event);},ops);
}
template<class Ops> std::uint32_t FindOriginalEventSymbolMethod(std::uint32_t owner,
    std::uint32_t key,Ops& ops) {
  return FindOriginalEventMethodImpl(owner,[&]{return key;},ops);
}
// USA 825BAC14..825BAC48: query has no disabled-owner guard.
// It updates event+20 only if a handler exists and returns its result.
template<class Ops> std::uint32_t QueryOriginalEvent(std::uint32_t owner,
    std::uint32_t event,Ops& ops) {
  const auto method=FindOriginalEventMethod(owner,event,ops);
  if(!method)return 0u;
  ops.WriteWord(event+20u,owner);
  const auto interpreter=ops.GetEventInterpreter(method);
  return ops.ExecuteEventMethod(interpreter,method,event);
}
// USA 825BAAD4..825BAB18: notification skips disabled owners and
// calls the release routine unconditionally before returning 1. The lower
// 826B2028 body requires a nonnull valid VM object; null in a mocked call
// trace is not evidence that the real release tolerates null.
template<class Ops> std::uint32_t NotifyOriginalEvent(std::uint32_t owner,
    std::uint32_t event,Ops& ops) {
  if(ops.ReadWord(owner+16u)&0x20000000u)return 0u;
  const auto method=FindOriginalEventMethod(owner,event,ops);
  if(!method)return 0u;
  ops.WriteWord(event+20u,owner);
  const auto interpreter=ops.GetEventInterpreter(method);
  ops.ReleaseEventResult(ops.ExecuteEventMethod(interpreter,method,event));
  return 1u;
}
} // namespace hulk::eor::source_fields
