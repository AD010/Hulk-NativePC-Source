#pragma once
#include <cstdint>

namespace hulk::eor::source_fields {
// USA 826B4B08: 16-bit bucket count, unsigned modulo, chained keys.
// Logical original-address witness for valid, acyclic tables.
template<class Ops> std::uint32_t FindOriginalEventHashEntry(std::uint32_t table,
    std::uint32_t key,Ops& ops) {
  const auto count=ops.ReadHalf(table+4u);
  if(!count)return 0u;
  auto entry=ops.ReadWord(ops.ReadWord(table)+4u*(key%count));
  while(entry && ops.ReadWord(entry)!=key)entry=ops.ReadWord(entry+12u);
  return entry;
}
// USA 826B502C..826B508C: entries with nonzero field+4 are skipped;
// the subsequent lookup must find another matching key in the same chain.
// The returned payload at +8 can itself be zero; do not skip that hit.
template<class Ops> std::uint32_t FindOriginalEventTableMethod(std::uint32_t table,
    std::uint32_t key,Ops& ops) {
  auto entry=FindOriginalEventHashEntry(table+8u,key,ops);
  while(entry) {
    if(!ops.ReadWord(entry+4u))return ops.ReadWord(entry+8u);
    entry=ops.ReadWord(entry+12u);
    while(entry && ops.ReadWord(entry)!=key)entry=ops.ReadWord(entry+12u);
  }
  return 0u;
}
// USA 82623F50 and 825BE6DC..825BE700: resource-local lookup first,
// then definition table at resource+8 -> +36. A null definition is a miss.
template<class Ops> std::uint32_t FindOriginalResourceEventMethod(std::uint32_t resource,
    std::uint32_t key,Ops& ops) {
  if(const auto method=FindOriginalEventTableMethod(resource+68u,key,ops))return method;
  const auto definition=ops.ReadWord(resource+8u);
  return definition?FindOriginalEventTableMethod(definition+36u,key,ops):0u;
}
// USA 826B2028: this is NOT a nullable release. The original reads
// value+4 immediately. Valid live VM objects only; caller proves lifetime.
// Zero count wraps, and only a resulting zero triggers virtual slot 0.
template<class Ops> void ReleaseOriginalVmValue(std::uint32_t value,Ops& ops) {
  const auto count=ops.ReadWord(value+4u)-1u;
  ops.WriteWord(value+4u,count);
  if(!count)ops.DestroyVmValue(ops.ReadWord(ops.ReadWord(value)),value);
}
} // namespace hulk::eor::source_fields
